# SPDX-License-Identifier: Apache-2.0
idf_component_register(
    SRCS main.c relay_cfg.c
    PRIV_REQUIRES espos_core espos_config espos_sk espos_ota espos_httpd espos_event esp_driver_gpio esp_timer)
espos_config_add_descriptor(config/relays.json)
