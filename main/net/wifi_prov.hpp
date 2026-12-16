#pragma once

// WiFi-настройка через SoftAP (приложение ESP SoftAP Prov), как у XiaoZhi.
namespace WifiProv {

bool isConfigured();     // флаг в NVS, что сеть уже настроена
void start();            // запустить SoftAP provisioning (до инициализации WiFi)
bool active();
void resetAndReboot();   // стереть настройки и перезагрузиться

} // namespace WifiProv
