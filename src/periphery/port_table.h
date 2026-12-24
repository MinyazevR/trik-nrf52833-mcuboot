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

#ifndef PORT_TABLE_H
#define PORT_TABLE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

/* Number of logical port IDs in the board contract. */
#define PORT_COUNT           14
#define PORT_SCHEMA_MAX_SIZE (2 + 3 * PORT_COUNT)

enum port_kind {
	PORT_ENCODER = 1,
	PORT_ANALOG = 2,
	PORT_PWM = 3,
	PORT_VECTOR = 4,
};

enum port_format {
	PORT_I16 = 1,
	PORT_I32 = 2,
	PORT_I16X3 = 3,
};

struct port_ops {
	/* Validate the payload and return bytes consumed, or a negative errno. */
	int (*set_value)(uint8_t channel, const uint8_t *payload, size_t length);
	void (*reset)(uint8_t channel);
};

/* Registration is startup-only. Optional ops must remain valid for the lifetime of the port. */
int port_register(uint8_t id, enum port_kind kind, enum port_format format, uint8_t channel,
		  const struct port_ops *ops);
/* Publish a complete little-endian payload while the caller holds irq_lock(). */
int port_publish_locked(uint8_t id, const uint8_t *payload, uint8_t length);
/* Copy serialized records into aligned storage while the caller holds irq_lock(). */
uint8_t port_snapshot(uint32_t *records);
/* Export the immutable schema into a buffer of at least PORT_SCHEMA_MAX_SIZE bytes. */
uint8_t port_schema(uint8_t *data);

/* Read the latest scalar value. Safe in an ISR; non-scalar ports return ENOTSUP. */
int port_read_value(uint8_t id, int32_t *value);
/* Thread context. Return bytes consumed on success, or a negative errno. */
int port_set_value(uint8_t id, const uint8_t *payload, size_t length);
int port_reset(uint8_t id);

#endif /* PORT_TABLE_H */
