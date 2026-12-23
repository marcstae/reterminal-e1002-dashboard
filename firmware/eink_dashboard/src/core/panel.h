// Waiting for the panel to finish a refresh. Portable, so that tests/test_core.cpp can play a panel.
#pragma once
#include <stdint.h>

namespace panel {

// How long BUSY was low, in ms since `start`; 0 = no completed refresh: no signal, a brief pulse or stuck.
// `low` = the panel is working; `nap` waits until that may have ended (light sleep), `tick` a few ms.
template <class Now, class Low, class Nap, class Tick>
uint32_t waitRefresh(uint32_t start, Now now, Low low, Nap nap, Tick tick) {
  uint32_t busy = now() - start;
  for (uint32_t t; (t = now() - start) < 60000;) {
    if (low()) {
      nap();
      busy = now() - start;  // the nap counts as busy: BUSY must then stay high for 50 ms like after a tick
    } else if (t >= 1500 && t - busy >= 50) {
      break;
    } else {
      tick();
    }
  }
  return low() || busy < 4000 || busy >= 60000 ? 0 : busy;
}

}  // namespace panel
