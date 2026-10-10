# Native Wayland auto clicker

This is a small C auto clicker for Hyprland and other compositors that expose
`wlr-virtual-pointer-unstable-v1`. It sends clicks through Wayland itself. It
does not open `/dev/input` or `/dev/uinput`, so it needs neither `sudo` nor
membership in the `input` group.

That distinction matters. Membership in `input` can let every process running
as your user read raw keyboard events. This program never reads an input
device. It only creates a virtual pointer through the compositor.

## Requirements

- A Wayland compositor with `wlr-virtual-pointer-unstable-v1`. Hyprland is
  tested.
- A C11 compiler, `pkg-config`, and the Wayland client development files.
- Linux input event headers.

## Build and use

```sh
make
./native-autoclicker start --cps 10 --button left
./native-autoclicker toggle
./native-autoclicker status
./native-autoclicker stop
```

`toggle` starts the server if it is not already running. That makes it handy
for one global Hyprland binding. The default is 10 clicks per second with the
left button.

Other useful commands:

```sh
./native-autoclicker pause
./native-autoclicker resume
./native-autoclicker start --paused --cps 20
./native-autoclicker run --cps 5
```

`run` stays in the foreground and is useful when debugging. `start` detaches
the process. The control socket lives in `XDG_RUNTIME_DIR`, has mode `0600`,
and is separate for each Wayland display.

To install it for the current user:

```sh
make install
```

No root access is used. The binary is installed at
`~/.local/bin/native-autoclicker`.

## NixOS

The repo has a flake, so you don't need a compiler installed globally:

```sh
nix develop -c make install   # build in a dev shell, install to ~/.local/bin
nix build                     # or build the package into ./result
nix run . -- toggle           # or run it straight from the flake
```

## Hyprland global hotkey

This machine uses Hyprland's Lua configuration format. Add this to
`~/.config/hypr/hyprland.lua`:

```lua
hl.bind("SUPER + F6", hl.dsp.exec_cmd(
    os.getenv("HOME") .. "/.local/bin/native-autoclicker toggle --cps 10"
), { description = "Toggle auto clicker" })
```

Then run `hyprctl reload`. Hyprland owns the global shortcut because Wayland
does not allow an ordinary app to watch every keyboard event.

## Limits

This targets Wayland compositors with the wlroots virtual pointer protocol.
Hyprland supports it. GNOME and KDE do not expose this protocol, so a portable
Wayland-wide build would need compositor-specific backends.

## License

MIT. The vendored protocol metadata retains its original license notice.
