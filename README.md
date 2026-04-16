# PipPD

PipPD is a compact Arduino/PlatformIO library for building USB Type-C sink-side PD flows around the FUSB302/FUSB302B.</br>
It is not a full USB-PD stack. The project is intentionally narrower: a clean FUSB302 PHY layer, a protocol layer for USB-PD packets plus a small PD 3.x subset, a sink policy layer for fixed/PPS negotiation, and a compact cable discovery helper for read-only e-marker identity probing.
