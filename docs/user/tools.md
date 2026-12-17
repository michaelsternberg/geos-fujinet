# PC Tools

To create a PDF of a geoWrite document, using a web browser, visit your FujiNet's web server, set the printer to "Epson 80", then choose print from geoWrite's file menu. When printing is complete, return to your FujiNet's web server and click on the printer icon to retrieve the PDF.

Use the following Python scripts on your Linux, macOS, or Windows PC for moving GEOS files between the PC and the Atari. They need
Python 3.11 or later. `md2geowrite` and `d64cvt` work on their own; the others need these repositories side by side:

    github.com/michaelsternberg/geos-atari    (the `big-sio` branch, its default)
    github.com/michaelsternberg/geos-fujinet

`geosimg` and `mkbigatr` are in geos-atari's `tools` directory, the others are in geos-fujinet's.
GEOS files travel as convert files (.cvt), the form used by the GEOS Store and CVT Install programs.

## geos-tnfsd: share a directory on your computer as drive B

`geos-tnfsd.py` starts a TNFS server for a given directory. The `.cvt` files within that directory
will be included in a virtual GEOS disk image. In FujiNet Config, add your PC's address as a host, then mount the virtual disk image (`BUILD.ATR`) from it in `D2:`; it will appear on the GEOS desktop as drive B.
Files saved on drive B appear in the shared directory. Files copied into the shared directory appear on drive B once you open it again on the DESK TOP.

    geos-tnfsd.py ~/mygeos
    geos-tnfsd.py ~/mygeos --read-only

Hidden files (.geos-*) keep the disk's state. Leave those alone.

## geosimg: copy files into and out of `.atr` images

For a floppy disk image that isn't mounted.

    geosimg.py list MYGEOS.ATR
    geosimg.py extract MYGEOS.ATR "My Letter" letter.cvt
    geosimg.py add MYGEOS.ATR game.cvt
    geosimg.py add --replace MYGEOS.ATR game.cvt
    geosimg.py delete MYGEOS.ATR "Old Game"
    geosimg.py check MYGEOS.ATR

## d64cvt: Export C64 GEOS files from `.d64` images

Additional GEOS software can be found on C64 `.d64` disk images. Well-behaved GEOS files may be able to run on the Atari unchanged. GEOS programs that interact directly with C64 hardware will not work. Fonts and documents should work. Use this tool to extract `.cvt` files from a `.d64` image.

    d64cvt.py list apps.d64
    d64cvt.py extract apps.d64 out/
    d64cvt.py extract apps.d64 out/ "geoPaint"

## md2geowrite: Markdown to geoWrite

Create a geoWrite document from Markdown. Pictures need Pillow (`pip install pillow`).

    md2geowrite.py notes.md
    md2geowrite.py notes.md --name "My Notes"

## mkbigatr: Create a fresh GEOS disk

Builds an ATR that boots GEOS. Needs `dir2atr` and a GEOS build (GEOS_BIGSIO.XEX: `make bigsio` in geos-atari).

    mkbigatr.py --xex GEOS_BIGSIO.XEX -o NEW.ATR
    mkbigatr.py --xex GEOS_BIGSIO.XEX -o NEW.ATR *.cvt
