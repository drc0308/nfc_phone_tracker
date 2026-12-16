#include <atomic>
#include <csignal>
#include <exception>
#include <iostream>

#include "app/app.h"

using nfc_phone_tracker::app::PhoneNFCTrackerApp;

namespace {

// std::signal takes a plain function, so the handler finds the app here.
std::atomic<PhoneNFCTrackerApp*> g_app{nullptr};

void HandleStopSignal(int) {
  if (auto* app = g_app.load()) {
    app->Exit();
  }
}

}  // namespace

int main() {
  try {
    auto app = PhoneNFCTrackerApp();
    g_app = &app;
    std::signal(SIGINT, HandleStopSignal);
    std::signal(SIGTERM, HandleStopSignal);
    app.Poll();       // waits here until a signal
    g_app = nullptr;  // a second Ctrl+C must not touch a destroyed app
  } catch (const std::exception& e) {
    std::cerr << e.what() << std::endl;
    return 1;
  }
  return 0;
}
