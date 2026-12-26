/* HIOS bounded PS/2 Set-1 keyboard and mouse decoders. SPDX-License-Identifier: MIT. */
#include "hios_input_ps2.h"

#include <limits.h>
#include <string.h>

static int usage_is_pressed(const hios_ps2_keyboard_t *state, uint8_t usage)
{
    return (state->pressed[usage >> 3] & (uint8_t)(1u << (usage & 7u))) != 0u;
}

static void usage_set_pressed(
    hios_ps2_keyboard_t *state, uint8_t usage, int pressed)
{
    const uint8_t mask = (uint8_t)(1u << (usage & 7u));
    if (pressed != 0) state->pressed[usage >> 3] |= mask;
    else state->pressed[usage >> 3] &= (uint8_t)~mask;
}

static uint32_t modifier_for_usage(uint8_t usage)
{
    if (usage >= 0xe0u && usage <= 0xe7u)
        return UINT32_C(1) << (usage - 0xe0u);
    return 0u;
}

static uint8_t set1_usage(uint8_t scan, int extended)
{
    if (extended != 0) {
        switch (scan) {
        case 0x1c: return 0x58u; /* Keypad Enter */
        case 0x1d: return 0xe4u; /* Right Control */
        case 0x35: return 0x54u; /* Keypad / */
        case 0x37: return 0x46u; /* Print Screen */
        case 0x38: return 0xe6u; /* Right Alt */
        case 0x47: return 0x4au; /* Home */
        case 0x48: return 0x52u; /* Up */
        case 0x49: return 0x4bu; /* Page Up */
        case 0x4b: return 0x50u; /* Left */
        case 0x4d: return 0x4fu; /* Right */
        case 0x4f: return 0x4du; /* End */
        case 0x50: return 0x51u; /* Down */
        case 0x51: return 0x4eu; /* Page Down */
        case 0x52: return 0x49u; /* Insert */
        case 0x53: return 0x4cu; /* Delete */
        case 0x5b: return 0xe3u; /* Left GUI */
        case 0x5c: return 0xe7u; /* Right GUI */
        case 0x5d: return 0x65u; /* Application */
        default: return 0u;
        }
    }

    switch (scan) {
    case 0x01: return 0x29u; /* Escape */
    case 0x02: return 0x1eu; case 0x03: return 0x1fu;
    case 0x04: return 0x20u; case 0x05: return 0x21u;
    case 0x06: return 0x22u; case 0x07: return 0x23u;
    case 0x08: return 0x24u; case 0x09: return 0x25u;
    case 0x0a: return 0x26u; case 0x0b: return 0x27u;
    case 0x0c: return 0x2du; case 0x0d: return 0x2eu;
    case 0x0e: return 0x2au; case 0x0f: return 0x2bu;
    case 0x10: return 0x14u; case 0x11: return 0x1au;
    case 0x12: return 0x08u; case 0x13: return 0x15u;
    case 0x14: return 0x17u; case 0x15: return 0x1cu;
    case 0x16: return 0x18u; case 0x17: return 0x0cu;
    case 0x18: return 0x12u; case 0x19: return 0x13u;
    case 0x1a: return 0x2fu; case 0x1b: return 0x30u;
    case 0x1c: return 0x28u; case 0x1d: return 0xe0u;
    case 0x1e: return 0x04u; case 0x1f: return 0x16u;
    case 0x20: return 0x07u; case 0x21: return 0x09u;
    case 0x22: return 0x0au; case 0x23: return 0x0bu;
    case 0x24: return 0x0du; case 0x25: return 0x0eu;
    case 0x26: return 0x0fu; case 0x27: return 0x33u;
    case 0x28: return 0x34u; case 0x29: return 0x35u;
    case 0x2a: return 0xe1u; case 0x2b: return 0x31u;
    case 0x2c: return 0x1du; case 0x2d: return 0x1bu;
    case 0x2e: return 0x06u; case 0x2f: return 0x19u;
    case 0x30: return 0x05u; case 0x31: return 0x11u;
    case 0x32: return 0x10u; case 0x33: return 0x36u;
    case 0x34: return 0x37u; case 0x35: return 0x38u;
    case 0x36: return 0xe5u; case 0x37: return 0x55u;
    case 0x38: return 0xe2u; case 0x39: return 0x2cu;
    case 0x3a: return 0x39u;
    case 0x3b: return 0x3au; case 0x3c: return 0x3bu;
    case 0x3d: return 0x3cu; case 0x3e: return 0x3du;
    case 0x3f: return 0x3eu; case 0x40: return 0x3fu;
    case 0x41: return 0x40u; case 0x42: return 0x41u;
    case 0x43: return 0x42u; case 0x44: return 0x43u;
    case 0x45: return 0x53u; case 0x46: return 0x47u;
    case 0x47: return 0x5fu; case 0x48: return 0x60u;
    case 0x49: return 0x61u; case 0x4a: return 0x56u;
    case 0x4b: return 0x5cu; case 0x4c: return 0x5du;
    case 0x4d: return 0x5eu; case 0x4e: return 0x57u;
    case 0x4f: return 0x59u; case 0x50: return 0x5au;
    case 0x51: return 0x5bu; case 0x52: return 0x62u;
    case 0x53: return 0x63u; case 0x57: return 0x44u;
    case 0x58: return 0x45u;
    default: return 0u;
    }
}

hios_input_status_t hios_ps2_keyboard_init(
    hios_ps2_keyboard_t *state, uint32_t device_id)
{
    if (state == NULL || device_id == 0u) return HIOS_INPUT_BAD_ARGUMENT;
    memset(state, 0, sizeof(*state));
    state->device_id = device_id;
    return HIOS_INPUT_OK;
}

static hios_input_status_t publish_key(
    hios_input_broker_t *broker, hios_ps2_keyboard_t *state,
    uint8_t usage, int pressed, uint64_t timestamp_ns)
{
    hios_input_event_t event;
    const int was_pressed = usage_is_pressed(state, usage);
    if (pressed == 0 && was_pressed == 0) return HIOS_INPUT_OK;

    hios_ps2_keyboard_t candidate = *state;
    usage_set_pressed(&candidate, usage, pressed);
    const uint32_t modifier = modifier_for_usage(usage);
    if (modifier != 0u) {
        if (pressed != 0) candidate.modifiers |= modifier;
        else candidate.modifiers &= ~modifier;
    }

    memset(&event, 0, sizeof(event));
    event.timestamp_ns = timestamp_ns;
    event.device_id = state->device_id;
    event.type = HIOS_INPUT_EVENT_KEY;
    event.data.key.usage = usage;
    event.data.key.pressed = (uint8_t)pressed;
    event.data.key.modifiers = candidate.modifiers;
    const hios_input_status_t status = hios_input_publish(broker, &event);
    if (status == HIOS_INPUT_OK) *state = candidate;
    return status;
}

hios_input_status_t hios_ps2_keyboard_flush(
    hios_input_broker_t *broker, hios_ps2_keyboard_t *state,
    uint64_t timestamp_ns)
{
    static const uint8_t pause_complete =
        (uint8_t)(sizeof((uint8_t[]){0x1du,0x45u,0xe1u,0x9du,0xc5u}) + 1u);
    if (broker == NULL || state == NULL || state->device_id == 0u ||
        timestamp_ns == 0u)
        return HIOS_INPUT_BAD_ARGUMENT;
    if (state->pause_index != pause_complete) return HIOS_INPUT_OK;

    hios_input_event_t events[2];
    memset(events, 0, sizeof(events));
    for (size_t i = 0u; i < 2u; ++i) {
        events[i].timestamp_ns = timestamp_ns;
        events[i].device_id = state->device_id;
        events[i].type = HIOS_INPUT_EVENT_KEY;
        events[i].data.key.usage = 0x48u; /* Pause */
        events[i].data.key.pressed = (uint8_t)(i == 0u);
        events[i].data.key.modifiers = state->modifiers;
    }
    const hios_input_status_t status =
        hios_input_publish_batch(broker, events, 2u);
    if (status == HIOS_INPUT_OK) state->pause_index = 0u;
    return status;
}

hios_input_status_t hios_ps2_keyboard_process(
    hios_input_broker_t *broker, hios_ps2_keyboard_t *state,
    uint8_t scan_byte, uint64_t timestamp_ns)
{
    static const uint8_t pause_tail[5] = {
        0x1du, 0x45u, 0xe1u, 0x9du, 0xc5u
    };
    static const uint8_t pause_complete = 6u;
    if (broker == NULL || state == NULL || state->device_id == 0u ||
        timestamp_ns == 0u)
        return HIOS_INPUT_BAD_ARGUMENT;

    if (state->pause_index == pause_complete) {
        const hios_input_status_t flush =
            hios_ps2_keyboard_flush(broker, state, timestamp_ns);
        if (flush != HIOS_INPUT_OK) return flush;
    }

    if (state->pause_index != 0u) {
        const uint8_t index = (uint8_t)(state->pause_index - 1u);
        if (index < sizeof(pause_tail) && scan_byte == pause_tail[index]) {
            ++state->pause_index;
            if (state->pause_index == pause_complete)
                return hios_ps2_keyboard_flush(broker, state, timestamp_ns);
            return HIOS_INPUT_OK;
        }
        state->pause_index = 0u;
        state->extended_prefix = 0u;
        /* The byte may be the start of a new sequence; process it below. */
    }

    if (scan_byte == 0xe1u) {
        state->extended_prefix = 0u;
        state->pause_index = 1u;
        return HIOS_INPUT_OK;
    }
    if (scan_byte == 0xe0u) {
        state->extended_prefix = 1u;
        return HIOS_INPUT_OK;
    }

    const int extended = state->extended_prefix != 0u;
    state->extended_prefix = 0u;
    const int pressed = (scan_byte & 0x80u) == 0u;
    const uint8_t scan = (uint8_t)(scan_byte & 0x7fu);

    /* E0 2A/E0 36 and their break bytes are Print-Screen fake shifts. */
    if (extended != 0 && (scan == 0x2au || scan == 0x36u))
        return HIOS_INPUT_OK;

    const uint8_t usage = set1_usage(scan, extended);
    if (usage == 0u) return HIOS_INPUT_OK;
    return publish_key(broker, state, usage, pressed, timestamp_ns);
}

hios_input_status_t hios_ps2_mouse_init(
    hios_ps2_mouse_t *state, uint32_t device_id, uint8_t packet_bytes)
{
    if (state == NULL || device_id == 0u ||
        (packet_bytes != HIOS_PS2_MOUSE_PACKET_MIN_BYTES &&
         packet_bytes != HIOS_PS2_MOUSE_PACKET_MAX_BYTES))
        return HIOS_INPUT_BAD_ARGUMENT;
    memset(state, 0, sizeof(*state));
    state->device_id = device_id;
    state->packet_bytes = packet_bytes;
    return HIOS_INPUT_OK;
}

static int32_t signed_byte(uint8_t value)
{
    return (value & 0x80u) != 0u
        ? (int32_t)value - 256
        : (int32_t)value;
}

static int32_t signed_nibble(uint8_t value)
{
    value &= 0x0fu;
    return (value & 0x08u) != 0u
        ? (int32_t)value - 16
        : (int32_t)value;
}

hios_input_status_t hios_ps2_mouse_flush(
    hios_input_broker_t *broker, hios_ps2_mouse_t *state,
    uint64_t timestamp_ns)
{
    if (broker == NULL || state == NULL || state->device_id == 0u ||
        timestamp_ns == 0u ||
        (state->packet_bytes != HIOS_PS2_MOUSE_PACKET_MIN_BYTES &&
         state->packet_bytes != HIOS_PS2_MOUSE_PACKET_MAX_BYTES))
        return HIOS_INPUT_BAD_ARGUMENT;
    if (state->packet_length != state->packet_bytes) return HIOS_INPUT_OK;

    const uint8_t flags = state->packet[0];
    const uint8_t raw_x = state->packet[1];
    const uint8_t raw_y = state->packet[2];
    const int x_sign = (flags & 0x10u) != 0u;
    const int y_sign = (flags & 0x20u) != 0u;

    if ((flags & 0xc0u) != 0u ||
        x_sign != ((raw_x & 0x80u) != 0u) ||
        y_sign != ((raw_y & 0x80u) != 0u)) {
        state->packet_length = 0u;
        return HIOS_INPUT_BAD_EVENT;
    }

    const int32_t dx = signed_byte(raw_x);
    const int32_t dy = -signed_byte(raw_y);
    uint8_t new_buttons = (uint8_t)(flags & 0x07u);
    if (state->packet_bytes == HIOS_PS2_MOUSE_PACKET_MAX_BYTES)
        new_buttons |= (uint8_t)(((state->packet[3] >> 4) & 0x03u) << 3);
    const uint8_t changed_buttons = (uint8_t)(new_buttons ^ state->buttons);
    hios_input_event_t events[7];
    size_t count = 0u;
    memset(events, 0, sizeof(events));

    if (dx != 0 || dy != 0) {
        events[count].timestamp_ns = timestamp_ns;
        events[count].device_id = state->device_id;
        events[count].type = HIOS_INPUT_EVENT_POINTER_MOTION;
        events[count].data.pointer_motion.delta_x_16_16 = dx * 65536;
        events[count].data.pointer_motion.delta_y_16_16 = dy * 65536;
        ++count;
    }

    for (uint8_t button = 0u;
         button < (state->packet_bytes == HIOS_PS2_MOUSE_PACKET_MAX_BYTES ? 5u : 3u);
         ++button) {
        const uint8_t mask = (uint8_t)(1u << button);
        if ((changed_buttons & mask) == 0u) continue;
        events[count].timestamp_ns = timestamp_ns;
        events[count].device_id = state->device_id;
        events[count].type = HIOS_INPUT_EVENT_POINTER_BUTTON;
        events[count].data.pointer_button.button = (uint16_t)(button + 1u);
        events[count].data.pointer_button.pressed =
            (uint8_t)((new_buttons & mask) != 0u);
        ++count;
    }

    if (state->packet_bytes == HIOS_PS2_MOUSE_PACKET_MAX_BYTES) {
        const int32_t wheel = signed_nibble(state->packet[3]);
        if (wheel != 0) {
            events[count].timestamp_ns = timestamp_ns;
            events[count].device_id = state->device_id;
            events[count].type = HIOS_INPUT_EVENT_POINTER_SCROLL;
            events[count].data.pointer_scroll.delta_y_16_16 = wheel * 65536;
            ++count;
        }
    }

    if (count != 0u) {
        const hios_input_status_t status =
            hios_input_publish_batch(broker, events, count);
        if (status != HIOS_INPUT_OK) return status;
    }
    state->buttons = new_buttons;
    state->packet_length = 0u;
    return HIOS_INPUT_OK;
}

hios_input_status_t hios_ps2_mouse_process(
    hios_input_broker_t *broker, hios_ps2_mouse_t *state,
    uint8_t packet_byte, uint64_t timestamp_ns)
{
    if (broker == NULL || state == NULL || state->device_id == 0u ||
        timestamp_ns == 0u ||
        (state->packet_bytes != HIOS_PS2_MOUSE_PACKET_MIN_BYTES &&
         state->packet_bytes != HIOS_PS2_MOUSE_PACKET_MAX_BYTES) ||
        state->packet_length > state->packet_bytes)
        return HIOS_INPUT_BAD_ARGUMENT;

    if (state->packet_length == state->packet_bytes) {
        const hios_input_status_t flush =
            hios_ps2_mouse_flush(broker, state, timestamp_ns);
        if (flush != HIOS_INPUT_OK) return flush;
    }

    if (state->packet_length == 0u && (packet_byte & 0x08u) == 0u)
        return HIOS_INPUT_OK;

    state->packet[state->packet_length++] = packet_byte;
    if (state->packet_length != state->packet_bytes)
        return HIOS_INPUT_OK;
    return hios_ps2_mouse_flush(broker, state, timestamp_ns);
}
