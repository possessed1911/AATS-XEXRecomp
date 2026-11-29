# America's Army: True Soldiers — Console Cheats & Debug Commands

Press **`F2`** in-game to open the Developer Console.  
You can run `listcmds` or `listvars` (or click the **Listcmds** / **Listvars** buttons) to see every command and variable actively registered at runtime, or `help <command>` for usage details.

> [!NOTE]
> The entries below were extracted directly from `default.xex` (`out/image.bin`). Some commands/variables may require an active mission or may be restricted/no-op in certain game modes.

## Player & Combat Cheats
| Command | Description |
| :--- | :--- |
| `god` | Toggle god mode / invulnerability |
| `ammo` | Give / modify ammo |
| `refill` | Refill ammo / equipment |
| `supplyAmmo` | Supply ammo |
| `kit` | Select / give kit |
| `teleport` | Teleport player |
| `loc` | Print / query current location |
| `mark` | Mark current location |
| `dist` | Measure distance |
| `run` | Run / execute action |
| `suicide` | Kill player |
| `reconstruct` | Reconstruct actor/state |
| `switchMe` | Switch player actor |
| `cisco` | Debug / internal command |
| `airstrike` | Trigger airstrike |
| `chopper` | Trigger chopper |

## Camera & AI Toggles
| Command | Description |
| :--- | :--- |
| `toggleAI` | Toggle AI on/off |
| `togglefreecamera` | Toggle free camera |
| `togglecameraview` | Cycle camera view |
| `toggleactionui` | Toggle action UI |
| `ToggleMoonDeath` | Toggle moon-death debug behavior |
| `TogglePopupTarget` | Toggle popup target |

## Gameplay & Skill Variables
| Variable | Notes |
| :--- | :--- |
| `infiniteSkillPoints` | Infinite skill points |
| `bonusFortitude` | Fortitude bonus |
| `bonusMedic` | Medic bonus |
| `bonusValor` | Valor bonus |
| `aimmodefov` | Aim-mode field of view |
| `fov` | Field of view |
| `useSunBlock` | Toggle sun block effect |

## Debug & Visual Overlays
| Command / Variable | Description |
| :--- | :--- |
| `showframerate` | Show framerate |
| `showframecounter` | Show frame counter |
| `ShowAllEnemies` | Show all enemies |
| `ShowHumanCounts` | Show human/actor counts |
| `ShowFakeGrenades` | Show fake grenades |
| `ShowSimParticles` | Show simulated particles |
| `ShowDamageLocations` | Show damage locations |
| `showDamagePlanes` | Show damage planes |
| `showGunShotLine` | Show gunshot trace lines |
| `showRocketPath` | Show rocket trajectories |
| `showautoaim` | Show auto-aim debug info |
| `showaimingass` | Show aiming assist debug info |
| `showObjectiveIndicators` | Show objective indicators |
| `ShowGameCounters` | Show game counters |
| `ShowMapObject` | Show map object |
| `ShowObject` | Show object |
| `ShowOrganization` | Show unit organization |
| `ShowSupplyPoint` | Show supply points |
| `showVehicleBoundingBoxes` | Show vehicle bounding boxes |
| `showVehicleBoundingSpheres` | Show vehicle bounding spheres |
| `showVehicleAimAtLocations` | Show vehicle aim-at locations |
| `ShowTankWheelPositions` | Show tank wheel positions |
| `showNeutralTurretDirections` | Show neutral turret directions |
| `showForestTrees` | Show forest trees |
| `showRoomTrees` | Show room trees |
| `showAimTargetScreen` | Show aim target screen |
| `togglewireframe` | Toggle wireframe rendering |
| `wireframeClearColor` | Set wireframe clear color |
| `debugExplosions` | Debug explosions |
| `debugScript` | Debug scripting |

## Console Utility & Diagnostics
| Command | Description |
| :--- | :--- |
| `Help` | Show help for commands |
| `Listcmds` | List all registered console commands |
| `Listvars` | List all registered console variables |
| `Listtypes` | List console variable types |
| `Exec` | Execute a `.cfg` script file |
| `exec2` | Execute script |
| `Alias` | Create a command alias |
| `Echo` | Print text to the console |
| `Rem` | Comment (no-op) |
| `findFiles` | Search mounted files |
| `refreshfiles` | Refresh file list |
| `logDamage` | Log damage events |
| `memorytrackstart` | Start memory tracking |
| `memorytrackstop` | Stop memory tracking |
| `memorytrackdump` | Dump memory tracking info |
| `memorytrackclear` | Clear memory tracking info |
| `dumpheapstats` | Dump heap statistics |
