{
  description = "A very basic flake";

  inputs = {
    nixpkgs.url = "https://channels.nixos.org/nixpkgs-unstable/nixexprs.tar.zst";
  };

  outputs = { self, nixpkgs }: {
    devShells = builtins.mapAttrs (system: pkgs: {
      default = pkgs.mkShell {
        packages = with pkgs; [
          gcc
          gnumake
          qemu
          tree
          sdl3
          OVMFFull
          compiledb
          gdb

          self.packages.${system}.bdf2c
        ];

        OVMF_ROOT = pkgs.OVMFFull.fd.outPath;
        UEFI_SHELL = "${pkgs.edk2-uefi-shell}/shell.efi";
      };
    }) nixpkgs.legacyPackages;

    packages = builtins.mapAttrs (
      system: pkgs:
      let
        inherit (pkgs) lib stdenv fetchgit;
      in
      rec {
        default = qemu-runner;

        qemu-runner = pkgs.writeShellApplication {
          name = "qemu-runner.sh";

          text = "";
        };

        bdf2c = stdenv.mkDerivation (finalAttrs: {
          pname = "bdf2c";
          version = "4-unstable-2010-09-24";

          src = fetchgit {
            url = "https://git.code.sf.net/p/bdf2c/code";
            rev = "7f6c27e8026699b60e3d475db615ade047d392c6";
            hash = "sha256-vBR5U+vRLfadwIZLRdC6fmXhfOc8OY9oWUGRDMMvnp8=";
          };

          hardeningDisable = [ "fortify" ]; # the Makefile builds with -Werror

          buildPhase = ''
            runHook preBuild
            make CC="$CC" CFLAGS="-Os $NIX_CFLAGS_COMPILE $NIX_CFLAGS_LINK"
            runHook postBuild
          '';

          installPhase = ''
            runHook preInstall
            install -Dm755 bdf2c -t $out/bin
            install -Dm444 bdf2c.1 -t $out/share/man/man1
            runHook postInstall
          '';

          meta = with lib; {
            description = "Converter for Adobe BDF fonts to C source files";
            mainProgram = "bdf2c";
            longDescription = ''
              bdf2c converts BDF (Glyph Bit Distribution Format) fonts into C
              header/source files, which can be used to embed fonts directly
              into executables.
            '';
            homepage = "https://bdf2c.git.code.sf.net/p/bdf2c/code";
            license = licenses.agpl3Only;
            platforms = platforms.all;
            maintainers = [ ];
          };
        });
      }
    ) nixpkgs.legacyPackages;
  };
}
