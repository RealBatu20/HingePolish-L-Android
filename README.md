# HingePolish

## Introduction

HingePolish is an open-source native mod for Minecraft Bedrock that makes vanilla doors, trapdoors, and fence gates swing open and closed instead of snapping between poses. It keeps the original block models, textures, and gameplay.

## Features

- Smooth swing transitions for supported vanilla doors, trapdoors, and fence gates.
- The upper and lower halves of a door move together.
- Fence-gate leaves pivot on their posts; the posts stay still.
- Rapid opening and closing continues from the current visual pose rather than restarting.
- Responds to block-state changes the client receives, including normal interactions and redstone.
- Visual only. No changes to collision, reach, block placement, redstone timing, or world settings.

## What's New in 1.0.2

Fence-gate leaves now pivot around the centerline of their actual hinge geometry, keeping the ends attached to the fixed posts and aligning the leaves as they close. Door and trapdoor behavior is unchanged.

## System Requirements

- Minecraft Bedrock **1.26.71.1**
- **LeviLauncher 1.7.8** with Preloader on a 64-bit ARM device (`arm64-v8a`)
- No resource pack, behavior pack, or server-side installation required

## Installation

**LeviMC Resources:** Select **Install → Client**, open LeviLauncher, and install it for your compatible Minecraft instance.

**Manual:** Download [HingePolish_1.0.2.levipack](https://github.com/RealBatu20/HingePolish-L-Android/releases/download/v1.0.2/HingePolish_1.0.2.levipack), import it in LeviLauncher, and enable it for that instance. Launch Minecraft through LeviLauncher.

## How to Use

Open or close a door, trapdoor, or fence gate as usual. The animation plays automatically; no keybinds or setup in the world are required.

## Important Notes

- The animation is visible only to clients with the mod enabled. It does not change multiplayer or Realm settings.
- The visual swing does not delay the actual block state or collision.
- Use the listed Bedrock build. Other versions and combinations with mods that replace the same block renderer are not guaranteed.

## Showcase

See the gameplay video in the **Gallery** tab on LeviMC Resources.

## Development Setup

The native implementation is in `src/android/`, with hinge math in `include/hp/`. Set `ANDROID_NDK_HOME` (NDK r28c), `PRELOADER_SDK` (0.2.3 headers), `PRELOADER_LIB` (ARM64), and `FMT_INCLUDE`, then run `tools/build.sh`. The standalone math tests run with `tools/test.sh`.

## Contributing and Support

Open an issue for bugs or suggestions, or submit a focused pull request. Include your Minecraft and LeviLauncher versions for compatibility reports.

## Credits and License

Created by **TheRealBatu**. HingePolish is open source under the [MIT License](LICENSE). Not affiliated with Mojang or Microsoft.
