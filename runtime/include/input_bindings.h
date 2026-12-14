#pragma once

// Input gate set by the settings overlay: while the F10 bar, a prompt, the startup cover or the controller
// setup wizard is open, game input (paired real Wii Remotes, and the virtual Wii Remote once one exists for this
// game) is held back.
namespace InputBindings {

void SetInputBlocked(bool blocked) noexcept;
bool InputBlocked() noexcept;

} // namespace InputBindings
