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

#ifndef SAADC_H
#define SAADC_H

#include <stdint.h>

int init_analog_sensors(void);
/* Read the latest completed scan by logical port ID; unbound ports return zero. */
int32_t saadc_get_port_value(uint8_t port_id);
/* Copy A1–A6. The caller masks interrupts to keep the completed scan stable. */
void saadc_capture(int32_t *out);

#endif
