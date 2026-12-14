#ifndef CYD_PINS_HPP
#define CYD_PINS_HPP

// Pins of the Cheap Yellow Display (ESP32-2432S028R). The panel is on the
// IO_MUX pins of HSPI, the touch controller on pins of its own.

namespace cyd::pins {

constexpr int LCD_SCK = 14;
constexpr int LCD_MOSI = 13;
constexpr int LCD_CS = 15;
constexpr int LCD_DC = 2;
constexpr int LCD_BACKLIGHT = 21;  // on when high

constexpr int TOUCH_SCK = 25;
constexpr int TOUCH_MOSI = 32;
constexpr int TOUCH_MISO = 39;  // input only
constexpr int TOUCH_CS = 33;
constexpr int TOUCH_IRQ = 36;  // input only; low while pressed

constexpr int LED_R = 4;  // on when low
constexpr int LED_G = 16;
constexpr int LED_B = 17;

}  // namespace cyd::pins

#endif
