#pragma once

// One grid for the main panel and the Nerd Zone, so rows line up across both.
namespace otter::layout
{
inline constexpr int mainW   = 664;
inline constexpr int nerdW   = 316;
inline constexpr int height  = 618;
inline constexpr int margin  = 12;

inline constexpr int headerY = 12,  headerH = 132;     // visible panel; paw hangs below
inline constexpr int stripY  = 162, stripH  = 34;      // presets / mode / otter mode
inline constexpr int knobsY  = 208, knobsH  = 118;
inline constexpr int chipsY  = 338, chipsH  = 26;
inline constexpr int bandsY  = 382, rowH    = 52, rowGap = 22;
inline constexpr int scaleY  = bandsY + 3 * rowH + 2 * rowGap + 4;

inline constexpr int gainColW  = 74;   // band gain readouts
inline constexpr int labelColW = 52;   // H / M / L

inline constexpr int rowTop (int rowFromTop) { return bandsY + rowFromTop * (rowH + rowGap); }
} // namespace otter::layout
