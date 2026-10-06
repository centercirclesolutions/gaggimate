#ifndef DEBUGAPIPLUGIN_H
#define DEBUGAPIPLUGIN_H

#include "../core/Plugin.h"

class AsyncWebServer;
class AsyncWebServerRequest;
class PluginManager;

// GET /api/debug/health: one small read-only JSON snapshot of memory, tasks, links and clock
// for external monitors. Constant-time calls only, since it answers on the web server task.
class DebugApiPlugin : public Plugin {
  public:
    void setup(Controller *controller, PluginManager *pluginManager) override;
    void loop() override {}

  private:
    void registerRoutes(AsyncWebServer *server);
    void handleHealth(AsyncWebServerRequest *request);

    Controller *controller = nullptr;
};

#endif // DEBUGAPIPLUGIN_H
