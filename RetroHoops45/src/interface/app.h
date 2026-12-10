// RetroHoops45 - application: menus, Quick Play, Franchise, match session
#pragma once

namespace app {

void init();
// One frame: input already polled. Draws into the display back buffer.
// Returns false when the player chose QUIT.
bool frame(float dt);

} // namespace app
