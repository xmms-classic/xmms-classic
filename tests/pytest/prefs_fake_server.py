"""Python fake control server for the preferences black-box cases.

Mirrors tests/prefs-fake-server.c, prefs-fake-server-batch.c and
prefs-fake-server-apply.c closely enough for the migrated pytest scenarios:
v2 hello probe, legacy plugin list, config get/set/snapshot/apply, plugin
identity batches, delayed and held replies, and request counters.
"""
import os
import pwd
import select
import socket
import struct
import threading
import time

CMD_PING = 31
CMD_PLUGIN_LIST = 61
CMD_PLUGIN_SET_ENABLED = 62
CMD_OUTPUT_SELECT = 65
CMD_CONFIG_GET = 66
CMD_CONFIG_SET = 67
CMD_CLIENT_REGISTER = 69
CMD_V2_HELLO = 73
CMD_PLUGIN_LIST_IDENTITIES = 74
CMD_PLUGIN_SET_ENABLED_IDENTITY = 75
CMD_PLUGIN_CONFIGURE_IDENTITY = 76
CMD_PLUGIN_ABOUT_IDENTITY = 77
CMD_OUTPUT_SELECT_IDENTITY = 78
CMD_CONFIG_SNAPSHOT = 86
CMD_PLUGIN_LIST_BATCH_IDENTITIES = 87
CMD_CONFIG_APPLY = 88

PLUGIN_INPUT = 0
PLUGIN_OUTPUT = 1

PLUGIN_ENABLED = 1 << 0
PLUGIN_SELECTED = 1 << 1
PLUGIN_CONFIGURABLE = 1 << 2
PLUGIN_ABOUTABLE = 1 << 3

PLUGIN_IDENTITIES_MAGIC = 0x584D5049
CONFIG_SNAPSHOT_MAGIC = 0x584D4353
CONFIG_APPLY_MAGIC = 0x584D4341
CONFIG_APPLY_OK = 0
CONFIG_APPLY_CONFLICT = 1

SEEDS = {
    "playlist_font": "fixed",
    "mainwin_font": "fixed",
    "generic_title_format": "%p - %t",
    "snap_distance": "17",
    "pause_between_songs_time": "3",
    "mouse_wheel_change": "4",
    "eqpreset_default_file": "dir_default.preset",
    "eqpreset_extension": "preset",
}


def reply_frame(payload):
    return struct.pack("<HxxI", 1, len(payload)) + payload


def status_payload(ok):
    return struct.pack("<HH", 1 if ok else 0, 0)


def value_payload(found, value):
    payload = struct.pack("<HH", 1 if found else 0, 0)
    if found and value is not None:
        payload += value.encode() + b"\0"
    return payload


def take_string(data, offset):
    end = data.find(b"\0", offset)
    if end < 0:
        return None, offset
    return data[offset:end].decode(errors="replace"), end + 1


class PrefsFakeServer:
    def __init__(self, tmp_dir, session):
        self.lock = threading.RLock()
        self.stop_event = threading.Event()
        self.values = {}
        self.missing_key = None
        self.legacy_batch = False
        self.legacy_lists = False
        self.malformed_snapshot = False
        self.refuse_sets = False
        self.refuse_output = False
        self.refuse_enable = False
        self.drop_apply_reply = False
        self.drop_apply_reply_body = False
        self.drop_apply_changes = False
        self.drop_apply_changes_from = 0
        self.hold_apply_reply = False
        self.apply_reply_reached = False
        self.apply_reply_released = False
        self.apply_reply_closed = False
        self.delay_command = -1
        self.delay_ms = 0
        self.hold_once = False
        self.hold_command = -1
        self.hold_released = False
        self.selected_output = 0
        self.last_output_index = -1
        self.last_set_key = None
        self.last_set_value = None
        self.last_apply_key = None
        self.last_apply_baseline = None
        self.last_apply_value = None
        self.last_identity = None
        self.counters = {
            "register_calls": 0, "list_calls": 0,
            "config_snapshot_calls": 0, "config_snapshot_started": 0,
            "plugin_batch_calls": 0, "snapshot_key_count": 0,
            "duplicate_snapshot_keys": 0, "mouse_snapshot_reads": 0,
            "mouse_get_calls": 0, "config_get_calls": 0,
            "config_set_calls": 0, "config_changed_sets": 0,
            "config_apply_calls": 0, "config_apply_edits": 0,
            "enable_calls": 0, "configure_calls": 0, "about_calls": 0,
            "output_select_calls": 0, "request_started": 0,
            "finished_requests": 0, "config_get_started": 0,
        }
        self.hold_conn = None
        user = pwd.getpwuid(os.getuid()).pw_name
        self.path = os.path.join(tmp_dir, "xmms_%s.%d" % (user, session))
        if os.path.exists(self.path):
            os.unlink(self.path)
        self.listener = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        self.listener.bind(self.path)
        self.listener.listen(8)
        self.listener.setblocking(False)
        self.thread = threading.Thread(target=self._accept_loop, daemon=True)
        self.thread.start()

    def seed(self):
        with self.lock:
            self.values.update(SEEDS)

    def set_value(self, key, value):
        with self.lock:
            self.values[key] = value

    def get_value(self, key):
        with self.lock:
            return self.values.get(key)

    def mark_missing(self, key):
        with self.lock:
            self.missing_key = key

    def set_delay(self, command, delay_ms):
        with self.lock:
            self.delay_command = command
            self.delay_ms = delay_ms

    def hold_next(self, command):
        with self.lock:
            self.hold_command = command
            self.hold_once = True
            self.hold_released = False

    def release_hold(self):
        with self.lock:
            self.hold_released = True

    def hold_apply(self):
        with self.lock:
            self.hold_apply_reply = True
            self.apply_reply_reached = False
            self.apply_reply_released = False
            self.apply_reply_closed = False

    def release_apply(self):
        with self.lock:
            self.apply_reply_released = True
            self.hold_apply_reply = False

    def apply_reply_reached_value(self):
        with self.lock:
            return self.apply_reply_reached

    def apply_reply_closed_value(self):
        with self.lock:
            return self.apply_reply_closed

    def counter(self, name):
        with self.lock:
            return self.counters[name]

    def _accept_loop(self):
        while not self.stop_event.is_set():
            try:
                ready, _, _ = select.select([self.listener], [], [], 0.05)
            except (OSError, ValueError):
                break
            if not ready:
                continue
            try:
                conn, _ = self.listener.accept()
            except OSError:
                continue
            conn.settimeout(2.0)
            try:
                self._handle_request(conn)
            finally:
                if conn is not self.hold_conn:
                    try:
                        conn.close()
                    except OSError:
                        pass

    @staticmethod
    def _read_exact(conn, count):
        data = b""
        while len(data) < count:
            chunk = conn.recv(count - len(data))
            if not chunk:
                return None
            data += chunk
        return data

    def _send(self, conn, payload):
        conn.sendall(reply_frame(payload))

    @staticmethod
    def _peer_closed(conn):
        try:
            ready, _, _ = select.select([conn], [], [], 0)
        except (OSError, ValueError):
            return True
        if not ready:
            return False
        try:
            return conn.recv(1, socket.MSG_PEEK) == b""
        except OSError:
            return True

    def _request_finished(self):
        with self.lock:
            self.counters["finished_requests"] += 1

    def _handle_request(self, conn):
        header = self._read_exact(conn, 8)
        if header is None:
            return
        _version, command, length = struct.unpack("<HHI", header)
        data = self._read_exact(conn, length) if length else b""
        if data is None:
            return
        if command == CMD_PING and len(data) == 16 and data[:4] == b"XM2H":
            self._handle_probe(conn, data)
            return
        delay_ms = 0
        held = False
        with self.lock:
            self.counters["request_started"] += 1
            if command == CMD_CONFIG_GET:
                self.counters["config_get_started"] += 1
            if command == CMD_CONFIG_SNAPSHOT:
                self.counters["config_snapshot_started"] += 1
            if self.hold_once and self.hold_command == command:
                self.hold_once = False
                held = True
        while held:
            with self.lock:
                if self.hold_released:
                    break
            if self.stop_event.is_set():
                with self.lock:
                    held = False
                self._request_finished()
                return
            time.sleep(0.005)
        with self.lock:
            if self.delay_ms > 0 and (
                    self.delay_command < 0 or self.delay_command == command):
                delay_ms = self.delay_ms
        if delay_ms:
            deadline = time.monotonic() + delay_ms / 1000.0
            while time.monotonic() < deadline:
                time.sleep(min(0.05, max(0.0, deadline - time.monotonic())))
        if held or delay_ms:
            if self._peer_closed(conn):
                self._request_finished()
                return
        if self._handle_batch(conn, command, data):
            self._request_finished()
            return
        keep_open = False
        with self.lock:
            if command == CMD_CLIENT_REGISTER:
                self.counters["register_calls"] += 1
                identity = data.split(b"\0", 1)[0].decode(errors="replace")
                if self.hold_conn is None and identity == "preferences":
                    self.hold_conn = conn
                    keep_open = True
                    self._send(conn, status_payload(True))
                else:
                    self._send(conn, status_payload(False))
            elif command == CMD_PLUGIN_LIST:
                self._handle_plugin_list(conn, data)
            elif command == CMD_CONFIG_GET:
                self._handle_config_get(conn, data)
            elif command == CMD_CONFIG_SET:
                self._handle_config_set(conn, data)
            elif command == CMD_PLUGIN_SET_ENABLED:
                self.counters["enable_calls"] += 1
                self._send(conn, status_payload(not self.refuse_enable))
            elif command == CMD_OUTPUT_SELECT:
                self.counters["output_select_calls"] += 1
                index = struct.unpack("<H", data[:2])[0] if len(data) >= 2 \
                    else 0
                self.last_output_index = index
                if self.refuse_output:
                    self._send(conn, status_payload(False))
                else:
                    self.selected_output = index
                    self._send(conn, status_payload(True))
            else:
                self._send(conn, status_payload(False))
        if not keep_open:
            pass
        self._request_finished()

    def _handle_probe(self, conn, data):
        _min_v, _max_v, capabilities, _reserved = struct.unpack(
            "<HHII", data[4:16]
        )
        caps = capabilities & 3  # PING | PLUGIN_IDENTITIES
        hello = struct.pack(
            "<HHIII16s", 2, 0, caps, 1024 * 1024, 0, b"\x5a" * 16
        )
        frame = struct.pack(
            "<4sBBHIII", b"XM2F", 2, 2, 0, 0, CMD_V2_HELLO, len(hello)
        ) + hello
        try:
            conn.sendall(frame)
        except OSError:
            pass

    def _handle_plugin_list(self, conn, data):
        payload = b""
        if len(data) >= 4:
            category, _reserved = struct.unpack("<HH", data[:4])
            self.counters["list_calls"] += 1
        else:
            self._send(conn, status_payload(False))
            return
        entries = b""
        if category == PLUGIN_OUTPUT:
            count = 2
            output_flags = PLUGIN_CONFIGURABLE | PLUGIN_ABOUTABLE
            for index, (identity, desc) in enumerate((
                    ("a.so", "Output A   [a.so]"),
                    ("b.so", "Output B   [b.so]"))):
                flags = output_flags | (
                    PLUGIN_SELECTED
                    if self.selected_output == index else 0
                )
                descriptor = desc.encode() + b"\0"
                entries += struct.pack(
                    "<HHHH", index, category, flags, len(descriptor)
                ) + descriptor
        else:
            count = 1
            flags = (PLUGIN_ENABLED | PLUGIN_SELECTED |
                     PLUGIN_CONFIGURABLE | PLUGIN_ABOUTABLE)
            descriptor = b"Only   [only.so]\0"
            entries += struct.pack(
                "<HHHH", 0, category, flags, len(descriptor)
            ) + descriptor
        self._send(conn, struct.pack("<I", count) + entries)

    def _handle_config_get(self, conn, data):
        section, offset = take_string(data, 0)
        key, _ = take_string(data, offset) if section is not None else \
            (None, offset)
        self.counters["config_get_calls"] += 1
        if key == "mouse_wheel_change":
            self.counters["mouse_get_calls"] += 1
        if self.missing_key is not None and self.missing_key == key:
            self._send(conn, value_payload(False, None))
            return
        value = self.values.get(key)
        if value is None:
            value = "FALSE"
            self.values[key] = value
        self._send(conn, value_payload(True, value))

    def _handle_config_set(self, conn, data):
        section, offset = take_string(data, 0)
        key, offset = take_string(data, offset)
        value, _ = take_string(data, offset)
        self.counters["config_set_calls"] += 1
        self.last_set_key = key
        self.last_set_value = value
        previous = self.values.get(key)
        if previous != value:
            self.counters["config_changed_sets"] += 1
        if self.refuse_sets:
            self._send(conn, status_payload(False))
        else:
            self.values[key] = value
            self._send(conn, status_payload(True))

    def _handle_batch(self, conn, command, data):
        if command == CMD_CONFIG_SNAPSHOT:
            self._handle_config_snapshot(conn, data)
            return True
        if command == CMD_CONFIG_APPLY:
            self._handle_config_apply(conn, data)
            return True
        if command == CMD_PLUGIN_LIST_IDENTITIES:
            self._handle_plugin_list_identities(conn, data)
            return True
        if command == CMD_PLUGIN_LIST_BATCH_IDENTITIES:
            self._handle_plugin_batch(conn, data)
            return True
        if command in (CMD_PLUGIN_SET_ENABLED_IDENTITY,
                       CMD_PLUGIN_CONFIGURE_IDENTITY,
                       CMD_PLUGIN_ABOUT_IDENTITY,
                       CMD_OUTPUT_SELECT_IDENTITY):
            self._handle_identity_command(conn, command, data)
            return True
        return False

    def _append_identity(self, payload, index, category, flags,
                         identity, description):
        identity_b = identity.encode() + b"\0"
        description_b = description.encode() + b"\0"
        payload += struct.pack(
            "<HHHHHH", index, category, flags, len(identity_b),
            len(description_b), 0,
        )
        payload += identity_b + description_b
        return payload

    def _category_identities(self, payload, category):
        count = 0
        if category == PLUGIN_OUTPUT:
            output_flags = PLUGIN_CONFIGURABLE | PLUGIN_ABOUTABLE
            payload = self._append_identity(
                payload, 0, category,
                output_flags | (PLUGIN_SELECTED
                                if self.selected_output == 0 else 0),
                "a.so", "Output A   [a.so]",
            )
            payload = self._append_identity(
                payload, 1, category,
                output_flags | (PLUGIN_SELECTED
                                if self.selected_output == 1 else 0),
                "b.so", "Output B   [b.so]",
            )
            count += 2
        else:
            flags = (PLUGIN_ENABLED | PLUGIN_SELECTED |
                     PLUGIN_CONFIGURABLE | PLUGIN_ABOUTABLE)
            payload = self._append_identity(
                payload, 0, category, flags, "only.so", "Only   [only.so]"
            )
            count += 1
        return payload, count

    def _handle_plugin_list_identities(self, conn, data):
        if self.legacy_lists or self.legacy_batch:
            self._send(conn, status_payload(False))
            return
        payload = struct.pack("<II", PLUGIN_IDENTITIES_MAGIC, 0)
        count = 0
        if len(data) >= 4:
            category, _reserved = struct.unpack("<HH", data[:4])
            self.counters["list_calls"] += 1
            payload, count = self._category_identities(payload, category)
        payload = struct.pack("<II", PLUGIN_IDENTITIES_MAGIC, count) + \
            payload[8:]
        self._send(conn, payload)

    def _handle_plugin_batch(self, conn, data):
        if self.legacy_batch or self.legacy_lists:
            self._send(conn, status_payload(False))
            return
        self.counters["plugin_batch_calls"] += 1
        body = b""
        count = 0
        if data and len(data) % 4 == 0 and len(data) // 4 <= 64:
            for index in range(len(data) // 4):
                category, _reserved = struct.unpack(
                    "<HH", data[index * 4:index * 4 + 4]
                )
                self.counters["list_calls"] += 1
                body, added = self._category_identities(body, category)
                count += added
        payload = struct.pack("<II", PLUGIN_IDENTITIES_MAGIC, count) + body
        self._send(conn, payload)

    def _handle_identity_command(self, conn, command, data):
        if command == CMD_PLUGIN_SET_ENABLED_IDENTITY:
            self.counters["enable_calls"] += 1
            if len(data) > 4:
                self.last_identity = data[4:].split(b"\0", 1)[0].decode(
                    errors="replace")
            self._send(conn, status_payload(not self.refuse_enable))
        elif command in (CMD_PLUGIN_CONFIGURE_IDENTITY,
                         CMD_PLUGIN_ABOUT_IDENTITY):
            if command == CMD_PLUGIN_CONFIGURE_IDENTITY:
                self.counters["configure_calls"] += 1
            else:
                self.counters["about_calls"] += 1
            if len(data) > 4:
                self.last_identity = data[4:].split(b"\0", 1)[0].decode(
                    errors="replace")
            self._send(conn, status_payload(True))
        elif command == CMD_OUTPUT_SELECT_IDENTITY:
            self.counters["output_select_calls"] += 1
            identity = data.split(b"\0", 1)[0].decode(errors="replace") \
                if data else ""
            self.last_identity = identity
            if identity == "a.so":
                self.last_output_index = 0
            elif identity == "b.so":
                self.last_output_index = 1
            if self.refuse_output:
                self._send(conn, status_payload(False))
                return
            if identity == "a.so":
                self.selected_output = 0
            elif identity == "b.so":
                self.selected_output = 1
            self._send(conn, status_payload(True))

    def _handle_config_snapshot(self, conn, data):
        if self.legacy_batch:
            self._send(conn, status_payload(False))
            return
        self.counters["config_snapshot_calls"] += 1
        if len(data) < 8:
            self._send(conn, status_payload(False))
            return
        magic, count = struct.unpack("<II", data[:8])
        if magic != CONFIG_SNAPSHOT_MAGIC or count > 1024 * 1024 // 8:
            self._send(conn, status_payload(False))
            return
        entries = b""
        reply_count = 0
        seen = set()
        offset = 8
        for index in range(count):
            if offset >= len(data):
                break
            section, offset = take_string(data, offset)
            if section is None or offset >= len(data):
                break
            key, offset = take_string(data, offset)
            if key is None:
                break
            self.counters["snapshot_key_count"] += 1
            if key == "mouse_wheel_change":
                self.counters["mouse_snapshot_reads"] += 1
            if key in seen:
                self.counters["duplicate_snapshot_keys"] += 1
            else:
                seen.add(key)
            found = not (self.missing_key is not None
                         and self.missing_key == key)
            value = self.values.get(key) if found else None
            if found and value is None:
                value = "FALSE"
                self.values[key] = value
            if self.malformed_snapshot and index == 0:
                value = "partial-bad"
                found = True
            key_b = key.encode() + b"\0"
            value_b = (value.encode() + b"\0") if found else b""
            entries += struct.pack(
                "<IIII", len(key_b), len(value_b), 1 if found else 0, 0
            ) + key_b + value_b
            reply_count += 1
            if self.malformed_snapshot:
                break
        header_count = count if self.malformed_snapshot else reply_count
        payload = struct.pack("<II", CONFIG_SNAPSHOT_MAGIC, header_count) + \
            entries
        self._send(conn, payload)

    def _handle_config_apply(self, conn, data):
        self.counters["config_apply_calls"] += 1
        if self.legacy_batch or len(data) < 8:
            self._send(conn, status_payload(False))
            return
        magic, count = struct.unpack("<II", data[:8])
        if magic != CONFIG_APPLY_MAGIC or count > 64:
            self._send(conn, status_payload(False))
            return
        offset = 8
        entries = b""
        for index in range(count):
            if len(data) - offset < 16:
                break
            section_len, key_len, baseline_len, value_len = struct.unpack(
                "<IIII", data[offset:offset + 16]
            )
            offset += 16
            if not section_len or not key_len or not baseline_len or \
                    not value_len or section_len > len(data) - offset:
                break
            section = data[offset:offset + section_len]
            offset += section_len
            if key_len > len(data) - offset:
                break
            key = data[offset:offset + key_len]
            offset += key_len
            if baseline_len > len(data) - offset:
                break
            baseline = data[offset:offset + baseline_len]
            offset += baseline_len
            if value_len > len(data) - offset:
                break
            value = data[offset:offset + value_len]
            offset += value_len
            if not (section.endswith(b"\0") and key.endswith(b"\0") and
                    baseline.endswith(b"\0") and value.endswith(b"\0")):
                break
            key_s = key[:-1].decode(errors="replace")
            baseline_s = baseline[:-1].decode(errors="replace")
            value_s = value[:-1].decode(errors="replace")
            self.counters["config_apply_edits"] += 1
            self.counters["config_set_calls"] += 1
            self.last_apply_key = key_s
            self.last_apply_baseline = baseline_s
            self.last_apply_value = value_s
            self.last_set_key = key_s
            self.last_set_value = value_s
            previous = self.values.get(key_s)
            status = CONFIG_APPLY_OK
            if previous is not None and previous != baseline_s and \
                    previous != value_s:
                status = CONFIG_APPLY_CONFLICT
                current = previous
            else:
                current = value_s
                if not self.drop_apply_changes and (
                        self.drop_apply_changes_from <= 0
                        or index < self.drop_apply_changes_from):
                    if previous != value_s:
                        self.counters["config_changed_sets"] += 1
                    if not self.refuse_sets:
                        self.values[key_s] = value_s
            key_b = key_s.encode() + b"\0"
            current_b = current.encode() + b"\0"
            entries += struct.pack(
                "<IIII", status, 0, len(key_b), len(current_b)
            ) + key_b + current_b
        held = False
        with self.lock:
            if self.hold_apply_reply:
                held = True
                self.apply_reply_reached = True
        while held:
            with self.lock:
                if self.apply_reply_released or self.stop_event.is_set():
                    break
            if self._peer_closed(conn):
                with self.lock:
                    self.apply_reply_closed = True
                    self.apply_reply_released = True
                break
            time.sleep(0.005)
        if offset != len(data) or self.refuse_sets:
            self._send(conn, status_payload(False))
            return
        if self.drop_apply_reply or (
                held and self.apply_reply_closed):
            return
        payload = struct.pack("<II", CONFIG_APPLY_MAGIC, count) + entries
        if self.drop_apply_reply_body:
            try:
                conn.sendall(struct.pack("<HxxI", 1, len(payload)))
            except OSError:
                pass
        else:
            self._send(conn, payload)

    def stop(self):
        self.stop_event.set()
        self.hold_released = True
        self.apply_reply_released = True
        if self.hold_conn is not None:
            try:
                self.hold_conn.close()
            except OSError:
                pass
            self.hold_conn = None
        try:
            self.listener.close()
        except OSError:
            pass
        self.thread.join(timeout=3)
        try:
            os.unlink(self.path)
        except OSError:
            pass
