/*
 * Protocol metadata for wlr-virtual-pointer-unstable-v1.
 *
 * Copyright (c) 2019 Josef Gajdusek
 *
 * Permission is hereby granted, free of charge, to any person obtaining a
 * copy of this software and associated documentation files (the "Software"),
 * to deal in the Software without restriction, including without limitation
 * the rights to use, copy, modify, merge, publish, distribute, sublicense,
 * and/or sell copies of the Software, and to permit persons to whom the
 * Software is furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.
 */

#include <wayland-client-protocol.h>
#include <wayland-util.h>

#include "wlr-virtual-pointer-unstable-v1-client-protocol.h"

static const struct wl_interface *protocol_types[] = {
    NULL,
    NULL,
    NULL,
    NULL,
    NULL,
    &wl_seat_interface,
    &zwlr_virtual_pointer_v1_interface,
    &wl_seat_interface,
    &wl_output_interface,
    &zwlr_virtual_pointer_v1_interface,
};

static const struct wl_message pointer_requests[] = {
    {"motion", "uff", protocol_types},
    {"motion_absolute", "uuuuu", protocol_types},
    {"button", "uuu", protocol_types},
    {"axis", "uuf", protocol_types},
    {"frame", "", protocol_types},
    {"axis_source", "u", protocol_types},
    {"axis_stop", "uu", protocol_types},
    {"axis_discrete", "uufi", protocol_types},
    {"destroy", "", protocol_types},
};

const struct wl_interface zwlr_virtual_pointer_v1_interface = {
    "zwlr_virtual_pointer_v1", 2, 9, pointer_requests, 0, NULL,
};

static const struct wl_message manager_requests[] = {
    {"create_virtual_pointer", "?on", protocol_types + 5},
    {"destroy", "", protocol_types},
    {"create_virtual_pointer_with_output", "2?o?on", protocol_types + 7},
};

const struct wl_interface zwlr_virtual_pointer_manager_v1_interface = {
    "zwlr_virtual_pointer_manager_v1", 2, 3, manager_requests, 0, NULL,
};
