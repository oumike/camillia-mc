// SPDX-License-Identifier: GPL-3.0-or-later
// Adapted from wadamesh variants/heltec_v4/LoRaFEMControl.h (GPL-3.0,
// ALLFATHER-BV/wadamesh): the Heltec V4 front-end module (GC1109 on V4.2,
// KCT8103L on V4.3), detected at boot from GPIO2's pull.
#pragma once
#if defined(DEVICE_HELTEC_V4_EXPANSION)
#include <stdint.h>

typedef enum {
    GC1109_PA,
    KCT8103L_PA,
    OTHER_FEM_TYPES
} LoRaFEMType;

class LoRaFEMControl
{
  public:
    LoRaFEMControl(){ }
    virtual ~LoRaFEMControl(){ }
    void init(void);
    void setSleepModeEnable(void);
    void setTxModeEnable(void);
    void setRxModeEnable(void);
    void setRxModeEnableWhenMCUSleep(void);
    void setLNAEnable(bool enabled);
    bool isLnaCanControl(void) { return lna_can_control; }
    void setLnaCanControl(bool can_control) { lna_can_control = can_control; }
    LoRaFEMType getFEMType(void) const { return fem_type; }
  private:
    LoRaFEMType fem_type=OTHER_FEM_TYPES;
    bool lna_enabled=false;
    bool lna_can_control=false;
};


#endif  // DEVICE_HELTEC_V4_EXPANSION
