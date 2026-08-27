/* Minimal client bindings generated from wlr-virtual-pointer-unstable-v1.xml. */
#ifndef WLR_VIRTUAL_POINTER_UNSTABLE_V1_CLIENT_PROTOCOL_H
#define WLR_VIRTUAL_POINTER_UNSTABLE_V1_CLIENT_PROTOCOL_H

#include <stdint.h>
#include <wayland-client.h>

struct zwlr_virtual_pointer_manager_v1;
struct zwlr_virtual_pointer_v1;

extern const struct wl_interface zwlr_virtual_pointer_manager_v1_interface;
extern const struct wl_interface zwlr_virtual_pointer_v1_interface;

static inline struct zwlr_virtual_pointer_v1 *
zwlr_virtual_pointer_manager_v1_create_virtual_pointer(
    struct zwlr_virtual_pointer_manager_v1 *manager, struct wl_seat *seat)
{
    struct wl_proxy *pointer = wl_proxy_marshal_flags(
        (struct wl_proxy *)manager, 0, &zwlr_virtual_pointer_v1_interface,
        wl_proxy_get_version((struct wl_proxy *)manager), 0, seat, NULL);
    return (struct zwlr_virtual_pointer_v1 *)pointer;
}

static inline void
zwlr_virtual_pointer_manager_v1_destroy(
    struct zwlr_virtual_pointer_manager_v1 *manager)
{
    wl_proxy_marshal_flags((struct wl_proxy *)manager, 1, NULL,
                           wl_proxy_get_version((struct wl_proxy *)manager),
                           WL_MARSHAL_FLAG_DESTROY);
}

static inline void
zwlr_virtual_pointer_v1_button(struct zwlr_virtual_pointer_v1 *pointer,
                               uint32_t time, uint32_t button, uint32_t state)
{
    wl_proxy_marshal_flags((struct wl_proxy *)pointer, 2, NULL,
                           wl_proxy_get_version((struct wl_proxy *)pointer), 0,
                           time, button, state);
}

static inline void
zwlr_virtual_pointer_v1_frame(struct zwlr_virtual_pointer_v1 *pointer)
{
    wl_proxy_marshal_flags((struct wl_proxy *)pointer, 4, NULL,
                           wl_proxy_get_version((struct wl_proxy *)pointer), 0);
}

static inline void
zwlr_virtual_pointer_v1_destroy(struct zwlr_virtual_pointer_v1 *pointer)
{
    wl_proxy_marshal_flags((struct wl_proxy *)pointer, 8, NULL,
                           wl_proxy_get_version((struct wl_proxy *)pointer),
                           WL_MARSHAL_FLAG_DESTROY);
}

#endif
