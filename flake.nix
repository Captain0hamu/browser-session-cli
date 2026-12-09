{
  description = "Native scoped browser-session CLI";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/e713fda5ec9fad59317d86214b1ee646a11896ea";
  outputs = { self, nixpkgs }:
    let
      system = "x86_64-linux";
      release = builtins.fromJSON (builtins.readFile ./release.json);
      pkgs = import nixpkgs {
        inherit system;
        config.allowUnfreePredicate = p:
          builtins.elem (nixpkgs.lib.getName p) [ "google-chrome" ];
      };
      native = with pkgs; [ cmake ninja pkg-config ];
      curlWs = pkgs.curl.override { websocketSupport = true; };
      libraries = (with pkgs; [ sqlite lz4 jansson openssl glib libsysprof-capture ]) ++ [ curlWs ];
      testPython = pkgs.python3.withPackages (p: [ p.pygobject3 p.cryptography ]);
      source = pkgs.lib.cleanSourceWith {
        src = self;
        filter = path: type:
          let name = baseNameOf path; in
          !(name == ".git" || name == "outputs" || name == ".cache" ||
            name == "__pycache__" || pkgs.lib.hasPrefix "build" name ||
            name == "result" || pkgs.lib.hasPrefix "result-" name);
      };
      package = pkgs.stdenv.mkDerivation {
        pname = release.name;
        version = release.version;
        src = source;
        nativeBuildInputs = native ++ [ pkgs.makeWrapper ];
        buildInputs = libraries;
        cmakeFlags = [ "-DBUILD_TESTING=OFF" ];
        postInstall = ''
          wrapProgram $out/bin/${release.name} \
            --set-default BSESS_FIREFOX_BINARY ${pkgs.firefox}/bin/firefox \
            --set-default BSESS_GECKODRIVER_BINARY ${pkgs.geckodriver}/bin/geckodriver
        '';
      };
      static = pkgs.pkgsStatic;
      portableCurl = static.curl.override { websocketSupport = true; };
      portable = static.stdenv.mkDerivation {
        pname = "${release.name}-portable";
        version = release.version;
        src = source;
        nativeBuildInputs = native ++ [ pkgs.python3 ];
        buildInputs = (with static; [ sqlite lz4 jansson openssl glib libsysprof-capture ]) ++ [ portableCurl ];
        cmakeFlags = [
          "-DBUILD_TESTING=OFF"
          "-DBSESS_STATIC_LINK=ON"
          "-DBSESS_PORTABLE_MATERIALS=ON"
          "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"
          "-DCMAKE_SKIP_RPATH=ON"
          "-DCMAKE_EXE_LINKER_FLAGS=-static"
        ];
        # Keep application .o files intact for LGPL replacement/relinking.
        dontStrip = true;
        # No wrapper or compiled-in browser/store path in the portable candidate.
      };
    in {
      packages.${system} = { default = package; ${release.legacy_name} = package;
        ${release.name} = package; inherit portable;
        portable-linker = static.binutils-unwrapped;
      };
      apps.${system} = {
        default = {
          type = "app";
          program = "${package}/bin/${release.name}";
          meta.description = "Scoped native browser-session inspection";
        };
        chrome-session = {
          type = "app";
          meta.description = "Temporary managed Google Chrome session";
          program = "${pkgs.writeShellScript "${release.name}-chrome-session" ''
            export BSESS_CHROME_BINARY=${pkgs.google-chrome}/bin/google-chrome-stable
            exec ${package}/bin/${release.name} browser launch chrome --temporary "$@"
          ''}";
        };
      };
      devShells.${system} = {
        default = pkgs.mkShell {
          packages = native ++ libraries ++ [ testPython ] ++ (with pkgs; [ bashInteractive dbus gobject-introspection gnome-keyring zsh fish clang-tools geckodriver ]);
          BSESS_FIREFOX_BINARY = "${pkgs.firefox}/bin/firefox";
          BSESS_TEST_PYTHON = "${testPython}/bin/python3";
        };
        browsers = pkgs.mkShell {
          packages = native ++ libraries ++ [ testPython ] ++ (with pkgs; [
            bashInteractive dbus gobject-introspection gnome-keyring zsh fish clang-tools firefox geckodriver google-chrome
          ]);
          BSESS_CHROME_BINARY = "${pkgs.google-chrome}/bin/google-chrome-stable";
          BSESS_FIREFOX_BINARY = "${pkgs.firefox}/bin/firefox";
          BSESS_TEST_PYTHON = "${testPython}/bin/python3";
        };
      };
    };
}
