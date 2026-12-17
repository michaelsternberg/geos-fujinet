# Making a release

**For the maintainer:** how a release is published and the public server, geos-fujinet.fly.dev, updated. You don't
need any of it to build the disk or run a server of your own (README.md, "Building the disk for your server");
deploying the public server takes the maintainer's fly.io login.

A release is the Atari disk built for the public server, the PC tools, and the public server updated to match.
The commands run from geos-fujinet's directory, with geos-atari and syn-ack-wire checked out next to it.

## 1. The sources

- geos-fujinet: `main`, everything committed and pushed. `make test` passes.
- geos-atari: the `big-sio` branch checked out and up to date (`git -C ../geos-atari pull`). The disk's GEOS is built from it,
  and `tools/geosimg.py` is a copy of its own (`make test` fails if they differ: copy it over and commit).
- syn-ack-wire: SYN-ACK WIRE and SYN-ACK Help built from its `main` for GEOS:

      make -C ../syn-ack-wire/client geos build/geos/synack-help.cvt

  If that checkout is on another branch, build in a worktree of `main` instead, and pass its `client` directory as
  `SYN_ACK_WIRE=...` to the `make -C platforms/atari` commands below. Without the two files the disk is built
  without the game.

## 2. The disk

    make -C platforms/atari FN_SERVER=N:HTTPS://geos-fujinet.fly.dev

- The disk is `platforms/atari/build/GEOS_FUJINET_130XE.ATR`. The last line should be `OK, 29 files` (27 without
  SYN-ACK WIRE).
- Always the public server's address: the default is `localhost`, for testing.
- The Reader's first record has only a few bytes to spare, and the server's address is compiled into it. If the
  link stops with a memory area overflow, the Reader has to shrink before the release.

## 3. Test it

On the Atari (`docs/dev/hardware-checklist.md`), at least: it boots, the date is right, and Headlines, Weather,
FujiNet Books and the GEOS Store work against the public server. The emulator can't judge pictures or colours: it
shows square pixels.

## 4. The public server

The GEOS Store's programs must be built for the public server too (the packages are compiled with FN_SERVER), and
the image needs Books' library, `server/books.db` (`tools/books_fetch.py` fetches only works it doesn't have yet):

    make packages FN_SERVER=N:HTTPS://geos-fujinet.fly.dev
    python3 tools/books_fetch.py
    make test
    cd server && fly deploy && cd ..

Then check it:

    curl -s https://geos-fujinet.fly.dev/v1/ping
    curl -s "https://geos-fujinet.fly.dev/v1/pkg/store.cvt?platform=atari" | cmp - server/packages/atari/store.cvt
    fly status -a geos-fujinet          # the machines: one in iad and one in fra (server/README.md, "Deploying")

## 5. Tag and publish

Write the release notes (what's new; the disk; the PC tools: geos-tnfsd needs geosimg.py beside it), then:

    git tag v0.2.0 && git push origin v0.2.0
    gh release create v0.2.0 --title "GEOS + FujiNet 0.2.0" --notes-file NOTES.md \
        platforms/atari/build/GEOS_FUJINET_130XE.ATR tools/geos-tnfsd.py tools/geosimg.py tools/md2geowrite.py \
        tools/d64cvt.py docs/user/tools.md

A fix found after publishing goes into a new release (v0.2.1) rather than moving the tag: anyone who fetched the
tag keeps the old commit under it.
