// SPDX-License-Identifier: GPL-3.0-or-later
// The ThinkNode M9's LR1110 driver: meshcomod's CustomLR1110Wrapper with the
// AGC reset from wadamesh variants/thinknode_m9/M9LR1110Wrapper.h (GPL-3.0,
// ALLFATHER-BV/wadamesh). Only mc_target.h includes this.
#pragma once

#include <helpers/radiolib/CustomLR1110Wrapper.h>

class M9LR1110Wrapper : public CustomLR1110Wrapper {
public:
  M9LR1110Wrapper(CustomLR1110& radio, mesh::MainBoard& board) : CustomLR1110Wrapper(radio, board) { }

  bool pollRxDone() override {
    return (((CustomLR1110*)_radio)->getIrqStatus() & RADIOLIB_LR11X0_IRQ_RX_DONE) != 0;
  }

  // Warm sleep powers down the DIO3 TCXO supply, and the M9's 32 MHz reference
  // runs from it, so the stock reset (lr11x0ResetAGC) would calibrate with no
  // clock. Re-apply TCXO mode in STDBY_RC first, then the DC-DC regulator, as
  // Semtech's lr11xx_driver reference requires (wadamesh m9Lr11x0ResetAGC).
  void doResetAGC() override {
    LR11x0* r = (LR11x0*)_radio;
    r->sleep(true, 0);
    r->standby(RADIOLIB_LR11X0_STANDBY_RC, true);
#if defined(LR11X0_DIO3_TCXO_VOLTAGE)
    if ((LR11X0_DIO3_TCXO_VOLTAGE) > 0.0f) r->setTCXO(LR11X0_DIO3_TCXO_VOLTAGE);
#endif
    r->setRegulatorDCDC();
    r->calibrate(RADIOLIB_LR11X0_CALIBRATE_ALL);
    const float freq = ((CustomLR1110*)_radio)->getFreqMHz();
    r->calibrateImageRejection(freq - 4.0f, freq + 4.0f);
    r->setRxBoostedGainMode(getRxBoostedGainMode());
  }
};
