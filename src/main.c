#include <errno.h>
#include <fcntl.h>
#include <linux/input-event-codes.h>
#include <poll.h>
#include <signal.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/timerfd.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include <wayland-client.h>

#include "wlr-virtual-pointer-unstable-v1-client-protocol.h"

#define APP_NAME "native-autoclicker"
#define DEFAULT_CPS 10.0
#define MAX_CPS 1000.0

struct config {
    double cps;
    uint32_t button;
    const char *button_name;
    bool paused;
};

struct wayland_state {
    struct wl_display *display;
    struct wl_registry *registry;
    struct zwlr_virtual_pointer_manager_v1 *manager;
    struct zwlr_virtual_pointer_v1 *pointer;
};

static volatile sig_atomic_t stop_requested;

static void on_signal(int signal_number)
{
    (void)signal_number;
    stop_requested = 1;
}

static void usage(FILE *stream)
{
    fprintf(stream,
            "Usage:\n"
            "  %s start [--cps RATE] [--button BUTTON] [--paused]\n"
            "  %s toggle [--cps RATE] [--button BUTTON]\n"
            "  %s pause | resume | status | stop\n"
            "  %s run [--cps RATE] [--button BUTTON] [--paused]\n"
            "\n"
            "BUTTON is left, right, or middle. RATE may be 0.1 to %.0f CPS.\n"
            "The run command stays in the foreground for debugging.\n",
            APP_NAME, APP_NAME, APP_NAME, APP_NAME, MAX_CPS);
}

static int make_socket_path(char *buffer, size_t size)
{
    const char *runtime_dir = getenv("XDG_RUNTIME_DIR");
    const char *display_name = getenv("WAYLAND_DISPLAY");
    char safe_display[48];
    size_t j = 0;

    if (!runtime_dir || !*runtime_dir) {
        fprintf(stderr, "%s: XDG_RUNTIME_DIR is not set\n", APP_NAME);
        return -1;
    }

    if (!display_name || !*display_name)
        display_name = "wayland";

    for (size_t i = 0; display_name[i] && j + 1 < sizeof(safe_display); ++i) {
        unsigned char c = (unsigned char)display_name[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '-' || c == '_')
            safe_display[j++] = (char)c;
        else
            safe_display[j++] = '_';
    }
    safe_display[j] = '\0';

    int written = snprintf(buffer, size, "%s/%s-%s.sock", runtime_dir,
                           APP_NAME, safe_display);
    if (written < 0 || (size_t)written >= size) {
        fprintf(stderr, "%s: runtime socket path is too long\n", APP_NAME);
        return -1;
    }
    return 0;
}

static int parse_cps(const char *text, double *result)
{
    char *end = NULL;
    errno = 0;
    double value = strtod(text, &end);
    if (errno || end == text || *end != '\0' || value < 0.1 ||
        value > MAX_CPS)
        return -1;
    *result = value;
    return 0;
}

static int parse_button(const char *text, struct config *config)
{
    if (strcmp(text, "left") == 0) {
        config->button = BTN_LEFT;
        config->button_name = "left";
    } else if (strcmp(text, "right") == 0) {
        config->button = BTN_RIGHT;
        config->button_name = "right";
    } else if (strcmp(text, "middle") == 0) {
        config->button = BTN_MIDDLE;
        config->button_name = "middle";
    } else {
        return -1;
    }
    return 0;
}

static int parse_options(int argc, char **argv, int start,
                         struct config *config, bool allow_paused)
{
    for (int i = start; i < argc; ++i) {
        if (strcmp(argv[i], "--cps") == 0) {
            if (++i >= argc || parse_cps(argv[i], &config->cps) < 0) {
                fprintf(stderr, "%s: --cps expects a number from 0.1 to %.0f\n",
                        APP_NAME, MAX_CPS);
                return -1;
            }
        } else if (strcmp(argv[i], "--button") == 0) {
            if (++i >= argc || parse_button(argv[i], config) < 0) {
                fprintf(stderr,
                        "%s: --button expects left, right, or middle\n",
                        APP_NAME);
                return -1;
            }
        } else if (strcmp(argv[i], "--paused") == 0 && allow_paused) {
            config->paused = true;
        } else {
            fprintf(stderr, "%s: unknown option: %s\n", APP_NAME, argv[i]);
            return -1;
        }
    }
    return 0;
}

static void registry_global(void *data, struct wl_registry *registry,
                            uint32_t name, const char *interface,
                            uint32_t version)
{
    struct wayland_state *state = data;
    if (strcmp(interface, "zwlr_virtual_pointer_manager_v1") != 0)
        return;

    uint32_t bind_version = version < 2 ? version : 2;
    state->manager = wl_registry_bind(
        registry, name, &zwlr_virtual_pointer_manager_v1_interface,
        bind_version);
}

static void registry_global_remove(void *data, struct wl_registry *registry,
                                   uint32_t name)
{
    (void)data;
    (void)registry;
    (void)name;
}

static const struct wl_registry_listener registry_listener = {
    .global = registry_global,
    .global_remove = registry_global_remove,
};

static int wayland_open(struct wayland_state *state)
{
    memset(state, 0, sizeof(*state));
    state->display = wl_display_connect(NULL);
    if (!state->display) {
        fprintf(stderr, "%s: cannot connect to the Wayland compositor\n",
                APP_NAME);
        return -1;
    }

    state->registry = wl_display_get_registry(state->display);
    if (!state->registry) {
        fprintf(stderr, "%s: cannot read the Wayland registry\n", APP_NAME);
        return -1;
    }
    wl_registry_add_listener(state->registry, &registry_listener, state);

    if (wl_display_roundtrip(state->display) < 0) {
        fprintf(stderr, "%s: Wayland registry roundtrip failed\n", APP_NAME);
        return -1;
    }
    if (!state->manager) {
        fprintf(stderr,
                "%s: this compositor does not expose "
                "wlr-virtual-pointer-unstable-v1\n",
                APP_NAME);
        return -1;
    }

    state->pointer = zwlr_virtual_pointer_manager_v1_create_virtual_pointer(
        state->manager, NULL);
    if (!state->pointer || wl_display_roundtrip(state->display) < 0) {
        fprintf(stderr, "%s: cannot create a Wayland virtual pointer\n",
                APP_NAME);
        return -1;
    }
    return 0;
}

static void wayland_close(struct wayland_state *state)
{
    if (state->pointer)
        zwlr_virtual_pointer_v1_destroy(state->pointer);
    if (state->manager)
        zwlr_virtual_pointer_manager_v1_destroy(state->manager);
    if (state->registry)
        wl_registry_destroy(state->registry);
    if (state->display) {
        wl_display_flush(state->display);
        wl_display_disconnect(state->display);
    }
}

static uint32_t monotonic_milliseconds(void)
{
    struct timespec now;
    if (clock_gettime(CLOCK_MONOTONIC, &now) < 0)
        return 0;
    uint64_t milliseconds = (uint64_t)now.tv_sec * 1000u;
    milliseconds += (uint64_t)now.tv_nsec / 1000000u;
    return (uint32_t)milliseconds;
}

static int emit_click(struct wayland_state *state, uint32_t button)
{
    uint32_t now = monotonic_milliseconds();
    zwlr_virtual_pointer_v1_button(state->pointer, now, button,
                                   WL_POINTER_BUTTON_STATE_PRESSED);
    zwlr_virtual_pointer_v1_frame(state->pointer);
    zwlr_virtual_pointer_v1_button(state->pointer, now, button,
                                   WL_POINTER_BUTTON_STATE_RELEASED);
    zwlr_virtual_pointer_v1_frame(state->pointer);
    return wl_display_flush(state->display) < 0 ? -1 : 0;
}

static int arm_timer(int timer_fd, double cps, bool active)
{
    struct itimerspec timer = {0};
    if (active) {
        uint64_t nanoseconds = (uint64_t)(1000000000.0 / cps + 0.5);
        timer.it_value.tv_nsec = 1;
        timer.it_interval.tv_sec = (time_t)(nanoseconds / 1000000000u);
        timer.it_interval.tv_nsec = (long)(nanoseconds % 1000000000u);
    }
    return timerfd_settime(timer_fd, 0, &timer, NULL);
}

static int connect_to_server(const char *socket_path)
{
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -1;

    struct sockaddr_un address = {0};
    address.sun_family = AF_UNIX;
    snprintf(address.sun_path, sizeof(address.sun_path), "%s", socket_path);
    if (connect(fd, (struct sockaddr *)&address, sizeof(address)) < 0) {
        int saved_errno = errno;
        close(fd);
        errno = saved_errno;
        return -1;
    }
    return fd;
}

static int bind_private_socket(int fd, const struct sockaddr_un *address)
{
    mode_t previous_umask = umask(0077);
    int result = bind(fd, (const struct sockaddr *)address, sizeof(*address));
    int saved_errno = errno;
    umask(previous_umask);
    errno = saved_errno;
    return result;
}

static int create_server_socket(const char *socket_path)
{
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0)
        return -1;

    struct sockaddr_un address = {0};
    address.sun_family = AF_UNIX;
    snprintf(address.sun_path, sizeof(address.sun_path), "%s", socket_path);

    if (bind_private_socket(fd, &address) < 0) {
        if (errno != EADDRINUSE) {
            int saved_errno = errno;
            close(fd);
            errno = saved_errno;
            return -1;
        }

        int probe = connect_to_server(socket_path);
        if (probe >= 0) {
            close(probe);
            close(fd);
            errno = EADDRINUSE;
            return -1;
        }
        if ((errno == ECONNREFUSED || errno == ENOENT) &&
            unlink(socket_path) == 0 &&
            bind_private_socket(fd, &address) == 0)
            goto bound;
        close(fd);
        return -1;
    }

bound:
    if (chmod(socket_path, S_IRUSR | S_IWUSR) < 0 || listen(fd, 8) < 0) {
        int saved_errno = errno;
        close(fd);
        unlink(socket_path);
        errno = saved_errno;
        return -1;
    }
    return fd;
}

static int write_all(int fd, const char *text)
{
    size_t remaining = strlen(text);
    while (remaining > 0) {
        ssize_t written = write(fd, text, remaining);
        if (written < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        text += written;
        remaining -= (size_t)written;
    }
    return 0;
}

static void handle_client(int listen_fd, int timer_fd,
                          const struct config *config, bool *active,
                          bool *running)
{
    int client = accept4(listen_fd, NULL, NULL, SOCK_CLOEXEC);
    if (client < 0)
        return;

    char command[64] = {0};
    ssize_t length = read(client, command, sizeof(command) - 1);
    if (length <= 0) {
        close(client);
        return;
    }
    command[strcspn(command, "\r\n \t")] = '\0';

    char response[160];
    if (strcmp(command, "toggle") == 0) {
        *active = !*active;
        if (arm_timer(timer_fd, config->cps, *active) < 0)
            snprintf(response, sizeof(response), "error: %s\n", strerror(errno));
        else
            snprintf(response, sizeof(response), "%s\n",
                     *active ? "active" : "paused");
    } else if (strcmp(command, "pause") == 0) {
        *active = false;
        arm_timer(timer_fd, config->cps, false);
        snprintf(response, sizeof(response), "paused\n");
    } else if (strcmp(command, "resume") == 0) {
        *active = true;
        arm_timer(timer_fd, config->cps, true);
        snprintf(response, sizeof(response), "active\n");
    } else if (strcmp(command, "status") == 0) {
        snprintf(response, sizeof(response),
                 "%s, %.3g CPS, %s button, pid %ld\n",
                 *active ? "active" : "paused", config->cps,
                 config->button_name, (long)getpid());
    } else if (strcmp(command, "stop") == 0) {
        *running = false;
        snprintf(response, sizeof(response), "stopped\n");
    } else {
        snprintf(response, sizeof(response), "error: unknown command\n");
    }

    write_all(client, response);
    close(client);
}

static void notify_parent(int ready_fd, const char *message)
{
    if (ready_fd >= 0) {
        write_all(ready_fd, message);
        close(ready_fd);
    }
}

static void detach_standard_streams(void)
{
    int null_fd = open("/dev/null", O_RDWR | O_CLOEXEC);
    if (null_fd < 0)
        return;
    dup2(null_fd, STDIN_FILENO);
    dup2(null_fd, STDOUT_FILENO);
    dup2(null_fd, STDERR_FILENO);
    if (null_fd > STDERR_FILENO)
        close(null_fd);
}

static int run_server(const struct config *config, const char *socket_path,
                      int ready_fd, bool detached)
{
    int listen_fd = -1;
    int timer_fd = -1;
    struct wayland_state wayland = {0};
    int result = EXIT_FAILURE;

    listen_fd = create_server_socket(socket_path);
    if (listen_fd < 0) {
        char message[256];
        snprintf(message, sizeof(message), "error: cannot create socket: %s\n",
                 strerror(errno));
        notify_parent(ready_fd, message);
        if (ready_fd < 0)
            fputs(message, stderr);
        return EXIT_FAILURE;
    }

    if (wayland_open(&wayland) < 0) {
        notify_parent(ready_fd, "error: Wayland setup failed\n");
        goto cleanup;
    }

    timer_fd = timerfd_create(CLOCK_MONOTONIC, TFD_CLOEXEC | TFD_NONBLOCK);
    if (timer_fd < 0 || arm_timer(timer_fd, config->cps, !config->paused) < 0) {
        char message[256];
        snprintf(message, sizeof(message), "error: cannot create timer: %s\n",
                 strerror(errno));
        notify_parent(ready_fd, message);
        if (ready_fd < 0)
            fputs(message, stderr);
        goto cleanup;
    }

    notify_parent(ready_fd, "ready\n");
    if (detached)
        detach_standard_streams();
    else
        printf("%s: %s at %.3g CPS with the %s button\n", APP_NAME,
               config->paused ? "paused" : "active", config->cps,
               config->button_name);

    bool active = !config->paused;
    bool running = true;
    while (running && !stop_requested) {
        struct pollfd descriptors[2] = {
            {.fd = listen_fd, .events = POLLIN},
            {.fd = timer_fd, .events = POLLIN},
        };
        int poll_result = poll(descriptors, 2, -1);
        if (poll_result < 0) {
            if (errno == EINTR)
                continue;
            break;
        }

        if (descriptors[0].revents & POLLIN)
            handle_client(listen_fd, timer_fd, config, &active, &running);

        if (descriptors[1].revents & POLLIN) {
            uint64_t expirations;
            if (read(timer_fd, &expirations, sizeof(expirations)) ==
                    (ssize_t)sizeof(expirations) &&
                active && emit_click(&wayland, config->button) < 0) {
                running = false;
            }
        }
    }
    result = EXIT_SUCCESS;

cleanup:
    if (timer_fd >= 0)
        close(timer_fd);
    wayland_close(&wayland);
    close(listen_fd);
    unlink(socket_path);
    return result;
}

static int start_background(const struct config *config,
                            const char *socket_path)
{
    int pipe_fds[2];
    if (pipe2(pipe_fds, O_CLOEXEC) < 0) {
        fprintf(stderr, "%s: pipe failed: %s\n", APP_NAME, strerror(errno));
        return EXIT_FAILURE;
    }

    pid_t child = fork();
    if (child < 0) {
        fprintf(stderr, "%s: fork failed: %s\n", APP_NAME, strerror(errno));
        close(pipe_fds[0]);
        close(pipe_fds[1]);
        return EXIT_FAILURE;
    }

    if (child == 0) {
        close(pipe_fds[0]);
        if (setsid() < 0) {
            notify_parent(pipe_fds[1], "error: setsid failed\n");
            _exit(EXIT_FAILURE);
        }
        signal(SIGHUP, SIG_IGN);
        int code = run_server(config, socket_path, pipe_fds[1], true);
        _exit(code);
    }

    close(pipe_fds[1]);
    char response[256] = {0};
    ssize_t length = read(pipe_fds[0], response, sizeof(response) - 1);
    close(pipe_fds[0]);
    if (length <= 0 || strncmp(response, "ready", 5) != 0) {
        if (length > 0)
            fputs(response, stderr);
        else
            fprintf(stderr, "%s: server exited before it was ready\n", APP_NAME);
        waitpid(child, NULL, 0);
        return EXIT_FAILURE;
    }

    printf("started, %.3g CPS, %s button%s\n", config->cps,
           config->button_name, config->paused ? ", paused" : "");
    return EXIT_SUCCESS;
}

/* Returns 2 when no server is running, 1 for another failure, and 0 on success. */
static int send_command(const char *socket_path, const char *command)
{
    int fd = connect_to_server(socket_path);
    if (fd < 0) {
        if (errno == ENOENT || errno == ECONNREFUSED)
            return 2;
        fprintf(stderr, "%s: cannot connect to server: %s\n", APP_NAME,
                strerror(errno));
        return 1;
    }

    char request[80];
    snprintf(request, sizeof(request), "%s\n", command);
    if (write_all(fd, request) < 0 || shutdown(fd, SHUT_WR) < 0) {
        fprintf(stderr, "%s: cannot send command: %s\n", APP_NAME,
                strerror(errno));
        close(fd);
        return 1;
    }

    char response[256];
    ssize_t length = read(fd, response, sizeof(response) - 1);
    close(fd);
    if (length < 0) {
        fprintf(stderr, "%s: cannot read response: %s\n", APP_NAME,
                strerror(errno));
        return 1;
    }
    response[length] = '\0';
    fputs(response, stdout);
    return strncmp(response, "error:", 6) == 0 ? 1 : 0;
}

int main(int argc, char **argv)
{
    struct config config = {
        .cps = DEFAULT_CPS,
        .button = BTN_LEFT,
        .button_name = "left",
        .paused = false,
    };
    char socket_path[sizeof(((struct sockaddr_un *)0)->sun_path)];

    if (argc < 2 || strcmp(argv[1], "--help") == 0 ||
        strcmp(argv[1], "-h") == 0) {
        usage(argc < 2 ? stderr : stdout);
        return argc < 2 ? EXIT_FAILURE : EXIT_SUCCESS;
    }
    if (make_socket_path(socket_path, sizeof(socket_path)) < 0)
        return EXIT_FAILURE;

    signal(SIGINT, on_signal);
    signal(SIGTERM, on_signal);
    signal(SIGPIPE, SIG_IGN);

    if (strcmp(argv[1], "start") == 0 || strcmp(argv[1], "run") == 0) {
        if (parse_options(argc, argv, 2, &config, true) < 0)
            return EXIT_FAILURE;

        int probe = connect_to_server(socket_path);
        if (probe >= 0) {
            close(probe);
            fprintf(stderr, "%s: already running\n", APP_NAME);
            return EXIT_FAILURE;
        }

        if (strcmp(argv[1], "run") == 0)
            return run_server(&config, socket_path, -1, false);
        return start_background(&config, socket_path);
    }

    if (strcmp(argv[1], "toggle") == 0) {
        if (parse_options(argc, argv, 2, &config, false) < 0)
            return EXIT_FAILURE;
        int command_result = send_command(socket_path, "toggle");
        if (command_result == 2)
            return start_background(&config, socket_path);
        return command_result == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    if (argc != 2) {
        fprintf(stderr, "%s: %s does not accept options\n", APP_NAME, argv[1]);
        return EXIT_FAILURE;
    }
    if (strcmp(argv[1], "pause") == 0 ||
        strcmp(argv[1], "resume") == 0 ||
        strcmp(argv[1], "status") == 0 ||
        strcmp(argv[1], "stop") == 0) {
        int command_result = send_command(socket_path, argv[1]);
        if (command_result == 2) {
            fprintf(stderr, "%s: not running\n", APP_NAME);
            return EXIT_FAILURE;
        }
        return command_result == 0 ? EXIT_SUCCESS : EXIT_FAILURE;
    }

    fprintf(stderr, "%s: unknown command: %s\n", APP_NAME, argv[1]);
    usage(stderr);
    return EXIT_FAILURE;
}
