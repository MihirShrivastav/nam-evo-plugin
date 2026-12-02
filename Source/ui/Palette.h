#pragma once

#include <cstdint>

namespace namevo::ui::palette
{
// Pure monochrome blacks & neutral greys (R == G == B, zero blue tint, zero glow).
inline constexpr uint32_t bg         = 0xFF0A0A0A; // outer matte studio black backdrop
inline constexpr uint32_t well       = 0xFF0E0E0E; // recessed toggle track well
inline constexpr uint32_t surface    = 0xFF141414; // floating borderless main cards
inline constexpr uint32_t card       = 0xFF1B1B1B; // borderless sub-cards (knobs, pills)
inline constexpr uint32_t capActive  = 0xFF262626; // Style C borderless dark active cap
inline constexpr uint32_t cardHover  = 0xFF2B2B2B; // hovered pill / icon button
inline constexpr uint32_t cardSel    = 0xFF222222; // selected tile interior
inline constexpr uint32_t overlayBg  = 0xFF151515; // elevated overlay sheet
inline constexpr uint32_t scrim      = 0xAA000000; // dim backdrop behind overlays
inline constexpr uint32_t line       = 0xFF262626; // subtle structural stroke where needed
inline constexpr uint32_t lineStrong = 0xFF3E3E3E; // inactive/bypassed ring stroke
inline constexpr uint32_t wire       = 0xFF363636; // inactive signal wire
inline constexpr uint32_t wireActive = 0xFF565656; // active signal wire

inline constexpr uint32_t text       = 0xFFF2F2F2; // high-contrast primary text
inline constexpr uint32_t textSub    = 0xFF9E9E9E; // secondary labels (crisp & legible)
inline constexpr uint32_t textDim    = 0xFF6E6E6E; // muted / disabled

// 5-Step Hierarchical Typography Scale (Chakra Petch, JUCE withHeight() metrics).
namespace type
{
inline constexpr float display = 22.0f; // Brand wordmark (NAM EVO)
inline constexpr float title   = 19.0f; // Dock & popover headings
inline constexpr float value   = 16.0f; // Knob numeric values, active rows
inline constexpr float control = 14.5f; // Buttons, pill toggles, knob labels, list rows
inline constexpr float caption = 13.5f; // Group headers, meter tags, chain captions, metadata
} // namespace type

// Pure, vibrant studio hardware accents (zero muddy dullness, zero glow).
inline constexpr uint32_t namRed     = 0xFFFF3B47; // NAM amp blocks (vivid signal crimson)
inline constexpr uint32_t irBlue     = 0xFF3898FF; // IR cabinet blocks (crisp cobalt blue)
inline constexpr uint32_t gold       = 0xFFFFC42E; // warning / limiter GR (bright studio amber)
inline constexpr uint32_t green      = 0xFF2EE87A; // Phase OK / Gate / Meters (vibrant emerald)
inline constexpr uint32_t white      = 0xFFF2F2F2; // High-contrast neutral ink
inline constexpr uint32_t trackBg    = 0xFF2A2A2A; // Empty knob arc / meter track

// Semantic aliases.
inline constexpr uint32_t namAmber   = namRed;
inline constexpr uint32_t irCyan     = irBlue;
inline constexpr uint32_t emerald    = green;
inline constexpr uint32_t coralRed   = namRed;
inline constexpr uint32_t amberWarn  = gold;
} // namespace namevo::ui::palette
