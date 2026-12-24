/* Copyright 2026 CyberTech Labs Ltd.
 *
 * Licensed under the Apache License, Version 2.0 (the "License");
 * you may not use this file except in compliance with the License.
 * You may obtain a copy of the License at
 *
 *     http://www.apache.org/licenses/LICENSE-2.0
 *
 * Unless required by applicable law or agreed to in writing, software
 * distributed under the License is distributed on an "AS IS" BASIS,
 * WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 * See the License for the specific language governing permissions and
 * limitations under the License. */

#include "port_table.h"
#include "telemetry.h"

#include <errno.h>
#include <string.h>
#include <zephyr/irq.h>
#include <zephyr/sys/byteorder.h>

static struct port_entry {
	const struct port_ops *ops;
	uint8_t kind;
	uint8_t format;
	uint8_t channel;
	uint8_t offset;
	uint8_t length;
} ports[PORT_COUNT];
static uint32_t record_words[TELEMETRY_RECORD_WORDS];
static uint8_t *const records = (uint8_t *)record_words;
static uint8_t used;

int port_register(uint8_t id, enum port_kind kind, enum port_format format, uint8_t channel,
		  const struct port_ops *ops)
{
	if (id >= PORT_COUNT || kind == 0 || ports[id].length) {
		return -EINVAL;
	}
	uint8_t length;
	switch (format) {
	case PORT_I16:
		length = 2;
		break;
	case PORT_I32:
		length = 4;
		break;
	case PORT_I16X3:
		length = 6;
		break;
	default:
		return -EINVAL;
	}
	if (used + 2 + length > TELEMETRY_RECORD_CAPACITY) {
		return -ENOSPC;
	}
	records[used] = id;
	records[used + 1] = length;
	ports[id] = (struct port_entry){
		.ops = ops,
		.kind = kind,
		.format = format,
		.channel = channel,
		.offset = used + 2,
		.length = length,
	};
	used += 2 + length;
	return 0;
}

int port_publish_locked(uint8_t id, const uint8_t *payload, uint8_t length)
{
	if (id >= PORT_COUNT || !length || ports[id].length != length) {
		return -EINVAL;
	}
	memcpy(records + ports[id].offset, payload, length);
	return 0;
}

uint8_t port_snapshot(uint32_t *out)
{
	/* Copy full words to bound the IRQ-masked path; USB sends only used bytes. */
	size_t count = (used + 3U) / 4U;
	for (size_t i = 0; i < count; i++) {
		out[i] = record_words[i];
	}
	return used;
}

uint8_t port_schema(uint8_t *data)
{
	data[0] = 1; /* Schema version */
	data[1] = 0;
	uint8_t offset = 2;
	for (uint8_t id = 0; id < PORT_COUNT; id++) {
		if (ports[id].length) {
			data[offset++] = id;
			data[offset++] = ports[id].kind;
			data[offset++] = ports[id].format;
			data[1]++;
		}
	}
	return offset;
}

int port_read_value(uint8_t id, int32_t *value)
{
	if (id >= PORT_COUNT || !ports[id].length) {
		return -ENODEV;
	}
	const uint8_t *payload = records + ports[id].offset;
	unsigned int key = irq_lock();
	int err = 0;
	if (ports[id].format == PORT_I16) {
		*value = (int16_t)sys_get_le16(payload);
	} else if (ports[id].format == PORT_I32) {
		*value = (int32_t)sys_get_le32(payload);
	} else {
		err = -ENOTSUP;
	}
	irq_unlock(key);
	return err;
}

int port_set_value(uint8_t id, const uint8_t *payload, size_t length)
{
	if (id >= PORT_COUNT) {
		return -ENOTSUP;
	}
	const struct port_entry *port = &ports[id];
	if (!port->ops || !port->ops->set_value) {
		return -ENOTSUP;
	}
	int consumed = port->ops->set_value(port->channel, payload, length);
	/* Keep a faulty handler from advancing a USB batch beyond its buffer. */
	if (consumed >= 0 && (size_t)consumed > length) {
		return -EIO;
	}
	return consumed;
}

int port_reset(uint8_t id)
{
	if (id >= PORT_COUNT || !ports[id].ops || !ports[id].ops->reset) {
		return -ENOTSUP;
	}
	ports[id].ops->reset(ports[id].channel);
	return 0;
}
