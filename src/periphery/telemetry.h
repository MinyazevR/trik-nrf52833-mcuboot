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

#ifndef TELEMETRY_H
#define TELEMETRY_H

#include <stdbool.h>
#include <stdint.h>

#define TELEMETRY_RECORD_CAPACITY 109
#define TELEMETRY_RECORD_WORDS    ((TELEMETRY_RECORD_CAPACITY + 3) / 4)

/*
 * Raw sample captured by the telemetry timer ISR. Serialization into the USB
 * packet happens later, in the transport thread, so the ISR only performs the
 * time-critical part: reading the ports at the exact sampling instant.
 */
struct telemetry_snapshot {
	uint64_t ts_ticks;
	uint32_t sequence;
	uint8_t length;
	uint32_t records[TELEMETRY_RECORD_WORDS];
};

/* Copy the latest snapshot out of the single latest-wins slot.
 * Returns false when no new sample is pending. */
bool take_periphery_snapshot(struct telemetry_snapshot *out);

#ifdef CONFIG_TRIK_CAPTURE_PROFILE
struct telemetry_capture_profile {
	uint32_t captures;
	uint32_t total_locked_cycles;
	uint32_t max_locked_cycles;
	uint32_t overwrites;
};

void telemetry_get_capture_profile(struct telemetry_capture_profile *out);
void telemetry_reset_capture_profile(void);
#endif

#endif /* TELEMETRY_H */
