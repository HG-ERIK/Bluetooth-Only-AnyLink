#pragma once

#include "hid_parse.h"

// ---------------------------------------------------------------------------
// Identificacion de la familia de mando para dibujar su layout en el Manager.
//
// Se basa en VID/PID (fuente mas fiable) y, como respaldo, en la marca/modelo
// que el plugin ya resolvio por perfil. No se adivina por el nombre comercial.
// Es codigo puro (sin XDK/USBD), por lo que se puede probar en host.
//
// Los disenos 2D del Manager son siluetas propias inspiradas en los diagramas
// oficiales de cada mando (posicion de sticks, cruceta, botones y gatillos).
// ---------------------------------------------------------------------------

enum PadDiagramLayout {
    PAD_LAYOUT_XBOX360 = 0,
    PAD_LAYOUT_XBOXONE,          // Xbox One / Series X|S
    PAD_LAYOUT_PLAYSTATION,      // PS1 / PS2 / PS3 (DualShock)
    PAD_LAYOUT_PLAYSTATION4,     // DualShock 4
    PAD_LAYOUT_PLAYSTATION5,     // DualSense
    PAD_LAYOUT_SWITCH,           // Switch Pro / Joy-Con
    PAD_LAYOUT_GAMECUBE,
    PAD_LAYOUT_NINTENDO_CLASSIC, // Wii Classic / Wii U Pro
    PAD_LAYOUT_N64,
    PAD_LAYOUT_WIIMOTE,          // Wii Remote + Nunchuk
    PAD_LAYOUT_GENERIC,
    PAD_LAYOUT_COUNT,
    PAD_LAYOUT_XBOX = PAD_LAYOUT_XBOX360 // alias legacy
};

