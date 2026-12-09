{
  description = "Native scoped browser-session CLI";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/e713fda5ec9fad59317d86214b1ee646a11896ea";
  outputs = { self, nixpkgs }:
    let
      system = "x86_64-linux";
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
        pname = "bsess";
        version = "0.2.0";
        src = source;
        nativeBuildInputs = native ++ [ pkgs.makeWrapper ];
        buildInputs = libraries;
        cmakeFlags = [ "-DBUILD_TESTING=OFF" ];
        postInstall = ''
          wrapProgram $out/bin/bsess \
            --set-default BSESS_FIREFOX_BINARY ${pkgs.firefox}/bin/firefox \
            --set-default BSESS_GECKODRIVER_BINARY ${pkgs.geckodriver}/bin/geckodriver
        '';
      };
      static = pkgs.pkgsStatic;
      portableCurl = static.curl.override { websocketSupport = true; };
      portable = static.stdenv.mkDerivation {
        pname = "bsess-portable";
        version = "0.2.0";
        src = source;
        nativeBuildInputs = native;
        buildInputs = (with static; [ sqlite lz4 jansson openssl glib libsysprof-capture ]) ++ [ portableCurl ];
        cmakeFlags = [
          "-DBUILD_TESTING=OFF"
          "-DBSESS_STATIC_LINK=ON"
          "-DCMAKE_SKIP_RPATH=ON"
          "-DCMAKE_EXE_LINKER_FLAGS=-static"
        ];
        # No wrapper or compiled-in browser/store path in the portable candidate.
        # Redistribution remains gated on application license and full notices.
      };
    in {
      packages.${system} = { default = package; bsess = package; inherit portable; };
      apps.${system} = {
        default = {
          type = "app";
          program = "${package}/bin/bsess";
          meta.description = "Scoped native browser-session inspection";
        };
        chrome-session = {
          type = "app";
          meta.description = "Temporary managed Google Chrome session";
          program = "${pkgs.writeShellScript "bsess-chrome-session" ''
            export BSESS_CHROME_BINARY=${pkgs.google-chrome}/bin/google-chrome-stable
            exec ${package}/bin/bsess browser launch chrome --temporary "$@"
          ''}";
        };
      };
      devShells.${system} = {
        default = pkgs.mkShell {
          packages = native ++ libraries ++ [ testPython ] ++ (with pkgs; [ dbus gobject-introspection gnome-keyring zsh fish clang-tools geckodriver ]);
          BSESS_FIREFOX_BINARY = "${pkgs.firefox}/bin/firefox";
          BSESS_TEST_PYTHON = "${testPython}/bin/python3";
        };
        browsers = pkgs.mkShell {
          packages = native ++ libraries ++ [ testPython ] ++ (with pkgs; [
            dbus gobject-introspection gnome-keyring zsh fish clang-tools firefox geckodriver google-chrome
          ]);
          BSESS_CHROME_BINARY = "${pkgs.google-chrome}/bin/google-chrome-stable";
          BSESS_FIREFOX_BINARY = "${pkgs.firefox}/bin/firefox";
          BSESS_TEST_PYTHON = "${testPython}/bin/python3";
        };
      };
    };
}
