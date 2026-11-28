# Monster models

Scripts that build monster models for the game in Blender.

| File | What |
|---|---|
| `bmd.py` | Reads and writes BMD models of version 10 (unencrypted), as `BMD::Open2` reads them, and computes the bone matrices of an action's key as the game does. |
| `iceangel.py` | Builds the Ice Angel (monster 700, `MONSTER_MODEL_ICE_ANGEL`). |

## The Ice Angel

A winged angel in white and grey, with a halo and silver hair. It reuses the
skeleton and the actions of the Dark Knight (`Data/Monster/Monster04.bmd`),
so it walks and attacks as the Dark Knight does; it holds the game's Rapier
item (group 0, number 2) on the Dark Knight's weapon bone, which
`Data/Monsters/Monsters.json` gives it as its equipment.

```powershell
& "C:\Program Files\Blender Foundation\Blender 4.1\blender.exe" --background --factory-startup --python tools/MonsterModels/iceangel.py -- src/bin out/iceangel
```

writes to `out/iceangel`:

- `Monster/IceAngel.bmd`, `Monster/iceangel_body.OZJ`, `Monster/iceangel_wing.OZJ`:
  copy them to `src/bin/Data/Monster`.
- `iceangel.blend`: the meshes in the Dark Knight's first pose, with a vertex
  group per bone, to look at them in Blender.
- `preview_*.png`: renders in some poses of the actions.

The script builds the meshes from parts that follow the bones (a BMD vertex
belongs to one bone), so changes are made in the script: the parts are in
`build_body` and `build_wings`, the colours of the textures in `body_texture`
and `wing_texture`. Changes made in the `.blend` file are not exported.
