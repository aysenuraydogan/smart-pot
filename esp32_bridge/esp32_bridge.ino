/*
  SMART POT - ESP32 wireless bridge (Arduino IDE, "esp32" board package by Espressif)

  Each pot = STM32F407G-DISC1 + one ESP32.
  The STM32 sends its text messages (one per line) over UART to the ESP32.
  The ESP32 sends them over ESP-NOW to the other pot's ESP32, which passes
  them to its own STM32 over UART. The STM32 code does not change.

  Wiring (per pot):
     ESP32 GPIO16 (RX2)  <-  STM32 PA2 (USART2 TX)
     ESP32 GPIO17 (TX2)  ->  STM32 PA3 (USART2 RX)
     ESP32 GND           --  STM32 GND
  Both run at 3.3 V logic, so no level shifter is needed.
  Power the ESP32 from its own USB cable (or 5V -> VIN).

  Flash the same sketch to both ESP32s. Use the same POT_GROUP on both,
  and a different one from the other teams in the class.
*/
#include <WiFi.h>
#include <esp_now.h>
#include <esp_wifi.h>

#define POT_GROUP     "POT1"      /* same on both pots, unique per team */
#define WIFI_CHANNEL  1
#define STM_RX_PIN    16          /* ESP32 receives from STM32 PA2 */
#define STM_TX_PIN    17          /* ESP32 sends to STM32 PA3 */
#define UART_BAUD     115200
#define MAX_MSG       64

static const uint8_t BROADCAST[6] = { 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF };

typedef struct { char text[MAX_MSG]; } Msg;
static QueueHandle_t rxQueue;      /* ESP-NOW callback -> loop() */

static char stmLine[MAX_MSG];
static size_t stmLen = 0;
static char usbLine[MAX_MSG];
static size_t usbLen = 0;

/* ---------- Radio -> STM32 ---------- */
static void handlePacket(const uint8_t *data, int len)
{
    const size_t g = strlen(POT_GROUP);
    if (len <= (int)g + 1 || len >= MAX_MSG + (int)g + 1) return;
    if (memcmp(data, POT_GROUP, g) != 0 || data[g] != '|') return;   /* other team */
    Msg m;
    int n = len - (int)g - 1;
    memcpy(m.text, data + g + 1, n);
    m.text[n] = 0;
    xQueueSend(rxQueue, &m, 0);
}

#if ESP_ARDUINO_VERSION_MAJOR >= 3
static void onRecv(const esp_now_recv_info_t *info, const uint8_t *data, int len)
{
    (void)info;
    handlePacket(data, len);
}
#else
static void onRecv(const uint8_t *mac, const uint8_t *data, int len)
{
    (void)mac;
    handlePacket(data, len);
}
#endif

/* ---------- STM32 -> radio ---------- */
static void sendToFriend(const char *text)
{
    char pkt[MAX_MSG + 8];
    int n = snprintf(pkt, sizeof pkt, "%s|%s", POT_GROUP, text);
    if (n <= 0 || n >= (int)sizeof pkt) return;
    esp_now_send(BROADCAST, (const uint8_t *)pkt, n);
    if (strncmp(text, "ST:", 3) != 0) Serial.printf("-> %s\n", text);   /* debug, hides status spam */
}

static void readLines(Stream &s, char *buf, size_t &len)
{
    while (s.available()) {
        char c = (char)s.read();
        if (c == '\r') continue;
        if (c == '\n') {
            buf[len] = 0;
            if (len) sendToFriend(buf);
            len = 0;
        } else if (len < MAX_MSG - 1) {
            buf[len++] = c;
        }
    }
}

void setup()
{
    Serial.begin(115200);                                        /* USB, for debugging */
    Serial2.begin(UART_BAUD, SERIAL_8N1, STM_RX_PIN, STM_TX_PIN); /* to STM32 */
    rxQueue = xQueueCreate(16, sizeof(Msg));

    WiFi.mode(WIFI_STA);
    WiFi.disconnect();
    esp_wifi_set_channel(WIFI_CHANNEL, WIFI_SECOND_CHAN_NONE);

    if (esp_now_init() != ESP_OK) {
        Serial.println("ESP-NOW init failed");
        return;
    }
    esp_now_register_recv_cb(onRecv);

    esp_now_peer_info_t peer = {};
    memcpy(peer.peer_addr, BROADCAST, 6);
    peer.channel = WIFI_CHANNEL;
    peer.encrypt = false;
    esp_now_add_peer(&peer);

    Serial.print("Smart pot bridge ready. MAC: ");
    Serial.println(WiFi.macAddress());
}

void loop()
{
    readLines(Serial2, stmLine, stmLen);   /* from STM32 */
    readLines(Serial,  usbLine, usbLen);   /* typing in Serial Monitor also sends (testing) */

    Msg m;
    while (xQueueReceive(rxQueue, &m, 0) == pdTRUE) {
        Serial2.print(m.text);
        Serial2.print('\n');
        if (strncmp(m.text, "ST:", 3) != 0) Serial.printf("<- %s\n", m.text);
    }
}
