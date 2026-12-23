idf_component_register(
    SRCS "main.c" "cistercian.c" "display.c" "light_sensor.c" "network.c" "ota.c"
         "portal.c" "portal_proto.c"
    INCLUDE_DIRS "."
    EMBED_FILES "ota.html" "setup.html"
    PRIV_REQUIRES app_update driver esp_app_format esp_event esp_http_server
                  esp_netif esp_timer esp_wifi lwip nvs_flash
)
