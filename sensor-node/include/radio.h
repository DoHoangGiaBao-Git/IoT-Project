#pragma once

#include "fire_protocol.h"

// Chi goi trong radio task. Loi radio khong duoc lam dung canh bao tai cho.
bool beginRadio();
// Dien nodeId/seq roi gui SensorReport toi central. false = radio tat hoac gui loi.
bool sendSensorReport(fireproto::SensorReport report);
