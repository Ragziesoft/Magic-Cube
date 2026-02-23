#include <pgmspace.h>

#define SECRET

const char WIFI_SSID[] = "Your SSID";
const char WIFI_PASSWORD[] = "Your Password";

// The MQTT topics that this device should publish/subscribe
#define MQTT_PUBLISH_TOPIC "home/magiccube/status"
#define MQTT_SUBSCRIBE_TOPIC "home/magiccube/command"
#define MQTT_CLIENT_ID  "MagicCube01"
#define MQTT_SERVER "192.168.0.12"
#define MQTT_PORT 1883
#define MQTT_USER "uaername"
#define MQTT_PASSWORD "password"
