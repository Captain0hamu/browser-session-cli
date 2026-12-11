{
  description = "Native scoped browser-session CLI";
  inputs.nixpkgs.url = "github:NixOS/nixpkgs/e713fda5ec9fad59317d86214b1ee646a11896ea";
  outputs = { self, nixpkgs }:
    let
      release = builtins.fromJSON (builtins.readFile ./release.json);
      systems = [ "x86_64-linux" "aarch64-linux" ];
      perSystem = nixpkgs.lib.genAttrs systems (system:
      let
       pkgs = import nixpkgs { inherit system; };
      native = with pkgs; [ cmake ninja pkg-config ];
      curlWs = pkgs.curl.override { websocketSupport = true; };
      libraries = (with pkgs; [ sqlite lz4 jansson openssl glib libsysprof-capture ]) ++ [ curlWs ];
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
      static = pkgs.pkgsStatic;
      mkPortable = target:
        let cross = target.stdenv.hostPlatform.system != system; in
        target.stdenv.mkDerivation {
        pname = "${release.name}-portable";
        version = release.version;
        src = source;
        nativeBuildInputs = (if cross then [
          pkgs.cmake pkgs.ninja target.buildPackages.pkg-config
         ] else native);
        buildInputs = (with target; [ sqlite lz4 jansson openssl glib libsysprof-capture ]) ++ [
          (target.curl.override { websocketSupport = true; })
        ];
        cmakeFlags = [
          "-DBUILD_TESTING=OFF"
          "-DBSESS_STATIC_LINK=ON"
           "-DBSESS_PORTABLE_MATERIALS=OFF"
          "-DCMAKE_EXPORT_COMPILE_COMMANDS=ON"
          "-DCMAKE_SKIP_RPATH=ON"
          "-DCMAKE_EXE_LINKER_FLAGS=-static"
        ] ++ pkgs.lib.optionals cross [
          "-DCMAKE_CROSSCOMPILING_EMULATOR=${pkgs.qemu}/bin/qemu-aarch64"
        ];
         # Verification builds can opt in to preserving relink materials.
         dontStrip = true;
         # This executable is not a development library: do not propagate
         # static dependency headers/tools into its runtime package closure.
         postFixup = ''
           rm -f "$out/nix-support/propagated-build-inputs"
         '';
         # No wrapper or compiled-in browser/store path in the portable candidate.
      };
      portable = mkPortable static;
    in {
      packages = { default = package; ${release.legacy_name} = package;
        ${release.name} = package; ${release.tui_name} = package; inherit portable;
        portable-linker = static.binutils-unwrapped;
      } // pkgs.lib.optionalAttrs (system == "x86_64-linux") {
        # Experimental cross candidate, not a verified release target.
        portable-aarch64 = mkPortable pkgs.pkgsCross.aarch64-multiplatform.pkgsStatic;
      };
      apps = {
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
       };
      devShells = {
        default = pkgs.mkShell {
           packages = native ++ libraries;
        };
      };
    });
    in {
      packages = nixpkgs.lib.mapAttrs (_: outputs: outputs.packages) perSystem;
      apps = nixpkgs.lib.mapAttrs (_: outputs: outputs.apps) perSystem;
      devShells = nixpkgs.lib.mapAttrs (_: outputs: outputs.devShells) perSystem;
    };
}
