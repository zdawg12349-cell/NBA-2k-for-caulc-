# assets/models

This folder holds no model files: every 3D model in RETRO HOOPS 45 is built in code when the game starts.

- Players and referees: `src/entities/player_model.cpp`
- Hoops, net and ball: `src/entities/hoop.cpp`
- Arena, stands, furniture and crowd: `src/entities/stadium.cpp`

Building the models in code keeps the `.tns` small and means nothing is loaded from disk at run time. See `ASSETS.md` for the details and the memory budget.
