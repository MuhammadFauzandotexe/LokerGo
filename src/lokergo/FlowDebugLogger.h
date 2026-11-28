#pragma once

class FlowDebugLogger {
public:
  static void begin();
  static void tick();

private:
  static void logScreenLoaded(int screenId);
};
