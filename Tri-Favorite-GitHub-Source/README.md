# Tri-Favorite

**Three favorites. Three colors. More control.**

## Features

- Three distinct colored favorite states
- Custom White, Red, and Green icons
- Integration with Skyrim's vanilla favorite system
- Built-in protection mechanisms
- Visual identification and organization of favorite items

## Installation Instructions

- Install the archive using your preferred mod manager, or
- Unpack the folder and place the Tri-Favorite folder into your Skyrim mods folder.
- Launch Skyrim through SKSE.

## Favorite Modes

### ⚪ White Favorite

“White Favorite” marks items as favorites, protecting them from being accidentally dropped or removed by disarm effects.

- Dropping: Protected
- Disarming: Protected
- Appears in the favorites menu

### 🔴 Red Favorite

“Red Favorite” is the most robust protection mode. It safeguards items against being sold, dropped, disarmed, or disenchanted. Additionally, items marked as “Red Favorites” are filtered out of the standard favorites list.

- Selling: Protected
- Dropping: Protected
- Disarming: Protected
- Disenchanting: Protected
- Favorites menu: Filtered out

### 🟢 Green Favorite

“Green Favorite” protects items from being sold, dropped, disarmed, or disenchanted. At the same time, it remains visible in the standard favorites menu.

- Selling: Protected
- Dropping: Protected
- Disarming: Protected
- Disenchanting: Protected
- Favorites menu: Visible

## Requirements

- Skyrim Script Extender (SKSE)
- Address Library for SKSE Plugins
- SkyUI

### Optional

- DIII – optional integration support for the icon (best used in conjunction)

## Compatibility

Tested on Skyrim Special Edition runtime **1.5.97.0**.

## Credits

- SKSE Team – Skyrim Script Extender
- meh321 – Address Library for SKSE Plugins
- SkyUI Team – SkyUI
- DIII Team/Author – Dynamic Inventory Icon Injector API
- powerof3 – Essential Favorites (behavioral reference)
- CommonLibSSE-NG contributors – Development library

## Copyright and License

Tri-Favorite © 2026 Razenka  
Licensed under **GPL-3.0-or-later**.

## AI Support

During the development of Tri-Favorite, ChatGPT (OpenAI) was utilized as an AI-powered development tool—assisting with tasks such as programming, debugging, problem-solving, providing technical explanations, drafting documentation, and navigating the seemingly endless complexities of integrating various licenses.

The development, implementation, and testing of the mod, as well as all fundamental decisions related to it, were carried out by the author.

## Development

Tri-Favorite is an SKSE plugin developed using CommonLibSSE-NG and XMake. The source code and existing build configuration are provided in this repository.

The project currently uses a CLibDT-based development/build environment. The existing build configuration is provided as used during development.
