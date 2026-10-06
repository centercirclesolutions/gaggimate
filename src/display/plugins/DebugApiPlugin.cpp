#include "DebugApiPlugin.h"

#include <ArduinoJson.h>
#include <ESPAsyncWebServer.h>
#include <WiFi.h>
#include <display/core/Controller.h>
#include <display/core/Event.h>
#include <display/core/PluginManager.h>
#include <display/util/PsramAllocator.h>
#include <esp_heap_caps.h>
#include <esp_sntp.h>
#include <esp_system.h>
#include <version.h>

namespace {
constexpr uint8_t HEALTH_SCHEMA_VERSION = 1;
constexpr time_t EPOCH_LOOKS_SET = 1700000000; // 2023-11-14; anything earlier is the unset clock

const char *resetReasonName(esp_reset_reason_t reason) {
    switch (reason) {
    case ESP_RST_POWERON:
        return "poweron";
    case ESP_RST_EXT:
        return "external";
    case ESP_RST_SW:
        return "software";
    case ESP_RST_PANIC:
        return "panic";
    case ESP_RST_INT_WDT:
        return "int_wdt";
    case ESP_RST_TASK_WDT:
        return "task_wdt";
    case ESP_RST_WDT:
        return "wdt";
    case ESP_RST_DEEPSLEEP:
        return "deepsleep";
    case ESP_RST_BROWNOUT:
        return "brownout";
    case ESP_RST_SDIO:
        return "sdio";
    default:
        return "unknown";
    }
}

void fillHeap(JsonObject obj, uint32_t caps) {
    obj["free"] = static_cast<uint32_t>(heap_caps_get_free_size(caps));
    obj["largest"] = static_cast<uint32_t>(heap_caps_get_largest_free_block(caps));
    obj["total"] = static_cast<uint32_t>(heap_caps_get_total_size(caps));
    obj["minimum_free"] = static_cast<uint32_t>(heap_caps_get_minimum_free_size(caps));
}
} // namespace

void DebugApiPlugin::setup(Controller *_controller, PluginManager *pluginManager) {
    controller = _controller;
    pluginManager->on("webui:server:register",
                      [this](Event const &event) { registerRoutes(event.getPointer<AsyncWebServer>("server")); });
}

void DebugApiPlugin::registerRoutes(AsyncWebServer *server) {
    if (server == nullptr)
        return;
    server->on("/api/debug/health", HTTP_GET, [this](AsyncWebServerRequest *request) { handleHealth(request); });
}

void DebugApiPlugin::handleHealth(AsyncWebServerRequest *request) {
    JsonDocument doc(&psramAllocator);
    const SystemInfo info = controller->getSystemInfo();
    GaggiMateClient *comms = controller->getClientController();

    doc["v"] = HEALTH_SCHEMA_VERSION;
    doc["uptime_ms"] = static_cast<uint32_t>(millis());
    doc["reset_reason"] = resetReasonName(esp_reset_reason());
    doc["display_version"] = BUILD_GIT_VERSION;
    doc["controller_version"] = info.version;
    doc["hardware"] = info.hardware;
    doc["protocol"] = info.protocolVersion;
    doc["protocol_local"] = gm_proto::PROTOCOL_VERSION;
    doc["mode"] = controller->getMode();
    doc["updating"] = controller->isUpdating();
    doc["sd"] = controller->isSDCard();

    JsonObject heap = doc["heap"].to<JsonObject>();
    fillHeap(heap["internal"].to<JsonObject>(), MALLOC_CAP_DEFAULT | MALLOC_CAP_INTERNAL);
    fillHeap(heap["psram"].to<JsonObject>(), MALLOC_CAP_SPIRAM);

    JsonObject tasks = doc["tasks"].to<JsonObject>();
    tasks["controller"] = controller->isTaskHealthy();
#ifndef GAGGIMATE_HEADLESS
    tasks["ui"] = controller->getUI()->isTaskHealthy();
#endif

    JsonObject ble = doc["ble"].to<JsonObject>();
    const bool bleConnected = comms->getClient() != nullptr && comms->getClient()->isConnected();
    ble["connected"] = bleConnected;
    ble["rssi"] = bleConnected ? comms->getClient()->getRssi() : 0;
    ble["latency_ms"] = comms->hasLatency() ? static_cast<int32_t>(comms->getLatencyMs()) : -1;
    ble["retransmits"] = comms->getRetransmits();

    JsonObject wifi = doc["wifi"].to<JsonObject>();
    wifi["connected"] = WiFi.status() == WL_CONNECTED;
    wifi["rssi"] = WiFi.RSSI();

    JsonObject clock = doc["time"].to<JsonObject>();
    const time_t now = time(nullptr);
    clock["epoch"] = static_cast<uint32_t>(now);
    clock["set"] = now > EPOCH_LOOKS_SET;
    clock["sntp"] = sntp_enabled() != 0;

    AsyncResponseStream *response = request->beginResponseStream("application/json");
    serializeJson(doc, *response);
    request->send(response);
}
