{
  description = "Oneko fork with fixed nearest-neighbor scaling, per-monitor fullscreen auto-hide, and Qt6 tray/configuration GUI";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixpkgs-unstable";
  };

  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f nixpkgs.legacyPackages.${system});
    in
    {
      packages = forAllSystems (pkgs:
        let
          pythonEnv = pkgs.python3.withPackages (ps: [ ps.pyqt6 ]);

          onekoPkg = pkgs.stdenv.mkDerivation {
            pname = "oneko";
            version = "1.3.0";
            src = self;

            nativeBuildInputs = [
              pkgs.makeWrapper
              pkgs.pkg-config
              pkgs.qt6.wrapQtAppsHook
              pkgs.python3
              pkgs.wayland-scanner
            ];

            buildInputs = [
              pkgs.libx11
              pkgs.libxext
              pkgs.libxrandr
              pkgs.xorgproto
              pkgs.wayland
              pkgs.wayland-protocols
              pkgs.wlr-protocols
              pkgs.qt6.qtbase
              pkgs.qt6.qtwayland
              pythonEnv
            ];

            dontWrapQtApps = true;

            buildPhase = ''
              runHook preBuild
              make CC=$CC \
                WAYLAND_SCANNER=wayland-scanner \
                WAYLAND_PROTOCOLS_DIR=${pkgs.wayland-protocols}/share/wayland-protocols \
                WLR_PROTOCOLS_DIR=${pkgs.wlr-protocols}/share/wlr-protocols
              runHook postBuild
            '';

            installPhase = ''
              runHook preInstall

              install -Dm755 oneko $out/bin/oneko
              install -Dm644 oneko.man $out/share/man/man6/oneko.6

              # Assets (XBM bitmaps/masks, KWin script, and Python GUI)
              mkdir -p $out/share/oneko/gui $out/share/oneko/kwin
              cp -r bitmaps bitmasks $out/share/oneko/
              install -Dm644 kwin/oneko-fullscreen-watcher.js $out/share/oneko/kwin/oneko-fullscreen-watcher.js
              install -Dm644 gui/xbm.py $out/share/oneko/gui/xbm.py
              install -Dm755 gui/oneko_gui.py $out/share/oneko/gui/oneko_gui.py

              # Desktop entry & pixel-art icon
              install -Dm644 share/applications/oneko-settings.desktop $out/share/applications/oneko-settings.desktop
              python3 gui/gen_icon.py bitmaps/neko/mati2.xbm bitmasks/neko/mati2_mask.xbm $out/share/icons/hicolor/128x128/apps/oneko.png
              install -Dm644 $out/share/icons/hicolor/128x128/apps/oneko.png $out/share/pixmaps/oneko.png

              # Wrapped Qt6 tray daemon and settings launcher
              makeWrapper ${pythonEnv}/bin/python3 $out/bin/oneko-tray \
                "''${qtWrapperArgs[@]}" \
                --add-flags "$out/share/oneko/gui/oneko_gui.py" \
                --set ONEKO_BIN "$out/bin/oneko" \
                --set ONEKO_DATA_DIR "$out/share/oneko" \
                --set ONEKO_KWIN_SCRIPT "$out/share/oneko/kwin/oneko-fullscreen-watcher.js"

              makeWrapper ${pythonEnv}/bin/python3 $out/bin/oneko-settings \
                "''${qtWrapperArgs[@]}" \
                --add-flags "$out/share/oneko/gui/oneko_gui.py" \
                --add-flags "--open-settings" \
                --set ONEKO_BIN "$out/bin/oneko" \
                --set ONEKO_DATA_DIR "$out/share/oneko" \
                --set ONEKO_KWIN_SCRIPT "$out/share/oneko/kwin/oneko-fullscreen-watcher.js"

              runHook postInstall
            '';

            meta = with pkgs.lib; {
              description = "Classic desktop pet cat with nearest-neighbor scaling, fullscreen auto-hide, and Qt6 configuration GUI";
              homepage = "https://github.com/mgomezch/oneko";
              license = licenses.publicDomain;
              platforms = platforms.linux;
              mainProgram = "oneko";
            };
          };
        in
        {
          oneko = onekoPkg;
          default = onekoPkg;
        }
      );

      devShells = forAllSystems (pkgs: {
        default = pkgs.mkShell {
          packages = [
            pkgs.pkg-config
            pkgs.libx11
            pkgs.libxext
            pkgs.libxrandr
            pkgs.xorgproto
            pkgs.wayland
            pkgs.wayland-scanner
            pkgs.wayland-protocols
            pkgs.wlr-protocols
            (pkgs.python3.withPackages (ps: [ ps.pyqt6 ps.pytest ]))
          ];
        };
      });
    };
}
