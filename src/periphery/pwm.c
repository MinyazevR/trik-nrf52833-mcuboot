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

#include "pwm.h"
#include "port_table.h"

#include <zephyr/kernel.h>
#include <zephyr/irq.h>
#include <zephyr/drivers/gpio.h>
#include <zephyr/drivers/pwm.h>
#include <zephyr/logging/log.h>
#include <zephyr/sys/byteorder.h>

LOG_MODULE_REGISTER(pwm, LOG_LEVEL_INF);

struct pwm_chan_config {
	struct pwm_dt_spec spec;
	struct gpio_dt_spec enable;
	struct gpio_dt_spec in;
	uint8_t id;
};

#define PWM_PORT_ENTRY(node)                                                                       \
	{.spec = PWM_DT_SPEC_GET(node),                                                            \
	 .enable = GPIO_DT_SPEC_GET_OR(node, enable, {0}),                                         \
	 .in = GPIO_DT_SPEC_GET_OR(node, in, {0}),                                                 \
	 .id = DT_REG_ADDR(node)},

static const struct pwm_chan_config pwm_channels[] = {
	DT_FOREACH_STATUS_OKAY(trik_servo_port, PWM_PORT_ENTRY)};

static uint32_t module_periods[ARRAY_SIZE(pwm_channels)];
K_MUTEX_DEFINE(pwm_config_lock);

static int set_pwm_channel_value(uint8_t ch_idx, uint32_t period_ns, uint32_t pulse_ns,
				 bool set_period)
{
	if (ch_idx >= ARRAY_SIZE(pwm_channels)) {
		return -EINVAL;
	}

	const struct pwm_chan_config *chan = &pwm_channels[ch_idx];

	k_mutex_lock(&pwm_config_lock, K_FOREVER);
	if (!set_period || period_ns == 0) {
		/* An explicit zero stops output; a pulse-only command keeps its pulse. */
		pulse_ns = set_period ? 0 : pulse_ns;
		period_ns = module_periods[ch_idx];
	}

	if (pulse_ns > period_ns) {
		pulse_ns = period_ns;
	}

	int err = pwm_set_dt(&chan->spec, period_ns, pulse_ns);
	if (err == 0) {
		module_periods[ch_idx] = period_ns;
		uint8_t payload[4];
		sys_put_le32(pulse_ns, payload);
		unsigned int key = irq_lock();
		port_publish_locked(chan->id, payload, sizeof(payload));
		irq_unlock(key);
	}
	k_mutex_unlock(&pwm_config_lock);
	return err;
}

static int pwm_set_value(uint8_t channel, const uint8_t *payload, size_t length)
{
	const size_t value_size = sizeof(uint32_t);

	if (length < value_size) {
		return -EMSGSIZE;
	}

	/* Legacy SET consumes one word for pulse or two words for period and pulse. */
	bool set_period = length >= 2 * value_size;
	size_t pulse_offset = set_period ? value_size : 0;
	uint32_t period = set_period ? sys_get_le32(payload) : 0;
	uint32_t pulse = sys_get_le32(payload + pulse_offset);
	int err = set_pwm_channel_value(channel, period, pulse, set_period);

	return err < 0 ? err : (int)(pulse_offset + value_size);
}

static const struct port_ops pwm_port_ops = {
	.set_value = pwm_set_value,
};

int init_pwm_channels(void)
{
	for (size_t i = 0; i < ARRAY_SIZE(pwm_channels); i++) {
		const struct pwm_chan_config *chan = &pwm_channels[i];

		if (chan->in.port != NULL) {
			if (!gpio_is_ready_dt(&chan->in)) {
				return -ENODEV;
			}

			int err = gpio_pin_configure_dt(&chan->in, GPIO_DISCONNECTED);

			if (err != 0) {
				return err;
			}
		}

		if (chan->enable.port != NULL) {
			if (!gpio_is_ready_dt(&chan->enable)) {
				return -ENODEV;
			}

			int err = gpio_pin_configure_dt(&chan->enable, GPIO_OUTPUT_INACTIVE);

			if (err != 0) {
				return err;
			}

			err = gpio_pin_set_dt(&chan->enable, 1);
			if (err != 0) {
				return err;
			}
		}

		if (!device_is_ready(chan->spec.dev)) {
			return -ENODEV;
		}

		module_periods[i] = chan->spec.period;

		int err = pwm_set_dt(&chan->spec, chan->spec.period, 0);
		if (err != 0) {
			return err;
		}
		err = port_register(chan->id, PORT_PWM, PORT_I32, i, &pwm_port_ops);
		if (err != 0) {
			return err;
		}
	}
	return 0;
}
