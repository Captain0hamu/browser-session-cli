{
  description = "Native scoped browser-session CLI";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/e713fda5ec9fad59317d86214b1ee646a11896ea";
  outputs = { self, nixpkgs }:
    let
      release = builtins.fromJSON (builtins.readFile ./release.json);
      systems = [ "x86_64-linux" "aarch64-linux" ];
      perSystem = nixpkgs.lib.genAttrs systems (system:
      let
      pkgs = import nixpkgs {
        inherit system;
        config.allowUnfreePredicate = p:
          builtins.elem (nixpkgs.lib.getName p) [ "google-chrome" ];
      };
      native = with pkgs; [ cmake ninja pkg-config ];
      curlWs = pkgs.curl.override { websocketSupport = true; };
      libraries = (with pkgs; [ sqlite lz4 jansson openssl glib libsysprof-capture ]) ++ [ curlWs ];
      testPython = pkgs.python3.withPackages (p: [ p.pygobject3 p.cryptography ]);
      testTools = [ testPython ] ++ (with pkgs; [
        bashInteractive dbus gobject-introspection gnome-keyring zsh fish clang-tools
      ]);
      source = pkgs.lib.cleanSourceWith {
        src = self;
        filter = path: type:
          let name = baseNameOf path; in
          !(name == ".git" || name == "outputs" || name == ".cache" ||
            name == "__pycache__" || (type == "directory" && pkgs.lib.hasPrefix "build" name) ||
            name == "result" || pkgs.lib.hasPrefix "result-" name);
      };
      package = pkgs.stdenv.mkDerivation {
        pname = release.name;
        version = release.version;
        src = source;
        nativeBuildInputs = native;
        buildInputs = libraries;
        cmakeFlags = [ "-DBUILD_TESTING=OFF" ];
      };
      withFirefox = pkgs.runCommand "${release.name}-with-firefox-${release.version}" {
        nativeBuildInputs = [ pkgs.makeWrapper ];
      } ''
          mkdir -p $out/bin
          # Keep the same core and preserve alias argv[0] dispatch explicitly.
          makeWrapper ${package}/bin/${release.name} $out/bin/${release.name} \
             --inherit-argv0 \
             --set-default BSESS_FIREFOX_BINARY ${pkgs.firefox}/bin/firefox \
             --set-default BSESS_GECKODRIVER_BINARY ${pkgs.geckodriver}/bin/geckodriver
          ln -s ${release.name} $out/bin/${release.legacy_name}
          ln -s ${release.name} $out/bin/${release.tui_name}
          ln -s ${package}/share $out/share
      '';
      runtimeClosure = pkgs.closureInfo { rootPaths = [ package ]; };
      static = pkgs.pkgsStatic;
      mkPortable = target:
        let cross = target.stdenv.hostPlatform.system != system; in
        target.stdenv.mkDerivation {
        pname = "${release.name}-portable";
        version = release.version;
        src = source;
        nativeBuildInputs = (if cross then [
          pkgs.cmake pkgs.ninja target.buildPackages.pkg-config
        ] else native) ++ [ pkgs.python3 ];
        buildInputs = (with target; [ sqlite lz4 jansson openssl glib libsysprof-capture ]) ++ [
          (target.curl.override { websocketSupport = true; })
        ];
        cmakeFlags = [
          "-DBUILD_TESTING=OFF"
          "-DBSESS_STATIC_LINK=ON"
          "-DBSESS_PORTABLE_MATERIALS=ON"
          "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"
          "-DCMAKE_SKIP_RPATH=ON"
          "-DCMAKE_EXE_LINKER_FLAGS=-static"
        ] ++ pkgs.lib.optionals cross [
          "-DCMAKE_CROSSCOMPILING_EMULATOR=${pkgs.qemu}/bin/qemu-aarch64"
        ];
        # Keep application .o files intact for LGPL replacement/relinking.
        dontStrip = true;
        # No wrapper or compiled-in browser/store path in the portable candidate.
      };
      portable = mkPortable static;
      hasChrome = system == "x86_64-linux";
    in {
      packages = { default = package; ${release.legacy_name} = package;
        ${release.name} = package; ${release.tui_name} = package; inherit portable;
        portable-linker = static.binutils-unwrapped;
        with-firefox = withFirefox;
      } // pkgs.lib.optionalAttrs (system == "x86_64-linux") {
        # Experimental cross candidate, not a verified release target.
        portable-aarch64 = mkPortable pkgs.pkgsCross.aarch64-multiplatform.pkgsStatic;
      };
      apps = {
        with-firefox = {
          type = "app";
          program = "${withFirefox}/bin/${release.name}";
          meta.description = "Native browser-session inspection with Firefox and geckodriver";
        };
        default = {
          type = "app";
          program = "${package}/bin/${release.name}";
          meta.description = "Scoped native browser-session inspection";
        };
        ${release.tui_name} = {
          type = "app";
          program = "${package}/bin/${release.tui_name}";
          meta.description = "Read-only scoped browser-session terminal interface";
        };
      } // pkgs.lib.optionalAttrs hasChrome {
        chrome-session = {
          type = "app";
          meta.description = "Temporary managed Google Chrome session";
          program = "${pkgs.writeShellScript "${release.name}-chrome-session" ''
            export BSESS_CHROME_BINARY=${pkgs.google-chrome}/bin/google-chrome-stable
            exec ${package}/bin/${release.name} browser launch chrome --temporary "$@"
          ''}";
        };
      };
      devShells = {
        default = pkgs.mkShell {
          packages = native ++ libraries;
        };
        tests = pkgs.mkShell {
          packages = native ++ libraries ++ testTools;
          BSESS_TEST_PYTHON = "${testPython}/bin/python3";
        };
        browsers = pkgs.mkShell ({
          packages = native ++ libraries ++ testTools ++ [ pkgs.firefox pkgs.geckodriver ]
            ++ pkgs.lib.optionals hasChrome [ pkgs.google-chrome ];
          BSESS_FIREFOX_BINARY = "${pkgs.firefox}/bin/firefox";
          BSESS_TEST_PYTHON = "${testPython}/bin/python3";
        } // pkgs.lib.optionalAttrs hasChrome {
          BSESS_CHROME_BINARY = "${pkgs.google-chrome}/bin/google-chrome-stable";
        });
      };
      checks.lean-runtime = pkgs.runCommand "${release.name}-lean-runtime" {} ''
        # Match store basenames only; do not instantiate browser requisites here.
        if grep -Ei '/[a-z0-9]{32}-(python[^/]*|firefox[^/]*|geckodriver[^/]*|google-chrome[^/]*|chromium[^/]*|cmake[^/]*|ninja[^/]*|pkg-config[^/]*|make-wrapper[^/]*|gobject-introspection[^/]*|gnome-keyring[^/]*|clang-tools[^/]*)$' ${runtimeClosure}/store-paths; then
          echo 'Unexpected browser, interpreter or build tool in native runtime closure' >&2
          exit 1
        fi
        for name in ${release.name} ${release.legacy_name} ${release.tui_name}; do
          test "$(od -An -tx1 -N4 ${package}/bin/$name | tr -d ' \n')" = 7f454c46
        done
        test -L ${package}/bin/${release.legacy_name}
        test -L ${package}/bin/${release.tui_name}
        test "$(readlink ${package}/bin/${release.legacy_name})" = ${release.name}
        test "$(readlink ${package}/bin/${release.tui_name})" = ${release.name}
        mkdir $out
        cp ${runtimeClosure}/store-paths $out/store-paths
      '';
    });
    in {
      packages = nixpkgs.lib.mapAttrs (_: outputs: outputs.packages) perSystem;
      apps = nixpkgs.lib.mapAttrs (_: outputs: outputs.apps) perSystem;
      devShells = nixpkgs.lib.mapAttrs (_: outputs: outputs.devShells) perSystem;
      checks = nixpkgs.lib.mapAttrs (_: outputs: outputs.checks) perSystem;
    };
}
