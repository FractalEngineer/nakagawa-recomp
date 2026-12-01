# Coded Arms development build

This fork branch adds native mouse look, WASD, Q/E menu controls, wheel and
number-key weapon selection, and per-game FOV, recoil and Lock On settings.
Use your own clean **Coded Arms (USA)** disc (ULUS10019, 1.01, [Redump 8468][disc]).
Other revisions have different code and memory layouts.

Press **[** or **]** to change pages in the in-game Plugin selection screen,
**I** or **J** for Info (Square), and **P** or **Enter** for the game's pause
menu (Start). **T** is Triangle. **Esc** opens the Nakagawa overlay.

## Windows setup

1. Set up the [Windows build tools](SETUP.md) and build the Nakagawa player with
   `mingw32-make player`.
2. Use an empty data folder for the development build. Copy
   `assets/titles/coded-arms-ulus10019.json` to `manifests/ULUS10019.json` in
   that folder. Copy `assets/input_profiles/coded-arms-keyboard-mouse.json` to
   `config/input_profile.json` there. For a folder with an existing input
   profile, add the preset's ULUS10019 entry to its `per_title` list to keep the
   existing mappings.
3. Start the built player with `--user-data-root=<folder>`. Import the verified
   disc and run **Build package** once. This prepares the selected executable
   and relocated image used to pin the development build.
4. In PowerShell, set both fingerprints from that verified build. The example
   uses `build/coded-arms-local` for the data folder.

   ```powershell
   $data = 'build/coded-arms-local'
   $elf = "$data/cache/packages/ULUS10019/selected.elf"
   $image = "$data/packages/ULUS10019/experimental-ulus10019_image.bin"
   $elfSha = (Get-FileHash -Algorithm SHA256 -LiteralPath $elf).Hash.ToLowerInvariant()
   $env:CODEGEN_USER_ARGS = "--coded-arms-elf-sha256=$elfSha"
   $env:NK_CODED_ARMS_IMAGE_SHA256 = (Get-FileHash -Algorithm SHA256 -LiteralPath $image).Hash.ToLowerInvariant()
   ```

5. Restart the player from that shell with the same data folder and rebuild
   the package. Codegen checks the primary executable before emitting hooks.
   The runtime also checks the loaded image. Keep both pins from the verified
   source when switching discs or inputs.

Choose **Enhanced** for Coded Arms on its game page, then open
**Settings → Coded Arms controls**. Turn on the features you want. Native mouse
look, wider FOV, recoil reduction, weapon wheel and number keys, and the
Lock On override each start off. Recoil reduction starts at 100% when enabled.
Authentic launches, recordings, replays, and pad scripts leave those features
off. The input preset maps ordinary PSP buttons and axes.

## Upstream package status

This development build scopes codegen hooks to the pinned executable. The
longer-term plan is to move the enhancements into a
[per-game Ace package][ace], tracked alongside [native aiming][aim].

[disc]: https://redump.org/disc/8468/
[ace]: https://github.com/Jstar269/Nakagawa-Recomp/issues/3522
[aim]: https://github.com/Jstar269/Nakagawa-Recomp/issues/1791
