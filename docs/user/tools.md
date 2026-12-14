# PC Tools

Easier on paper: on FujiNet's web page set the printer to "Epson 80", then choose print in geoWrite's file menu.
FujiNet makes a PDF of it.

Python scripts for a Linux, macOS or Windows PC, for moving GEOS files between the PC and the Atari. They need
Python 3.11 or later, and both repositories side by side:

    github.com/michaelsternberg/geos-atari    (its big-sio branch)
    github.com/michaelsternberg/geos-fujinet

geosimg and mkbigatr are in geos-atari's tools folder, the others in geos-fujinet's.
GEOS files travel as convert files (.cvt), the form the GEOS Store and CVT Install use.

## geos-tnfsd: share a folder on your computer as drive B

A TNFS server: the folder's .cvt files are a GEOS disk. Add it as a host in FujiNet and mount its ATR in D2:.
Files saved on drive B appear in the folder; files copied into the folder appear on drive B (open it again on
DESK TOP).

    geos-tnfsd.py ~/geos
    geos-tnfsd.py ~/geos --read-only

Its .geos-* files keep the disk's state: leave them alone.

## geosimg: files in and out of an ATR

For an image that isn't mounted.

    geosimg.py list GEOS.ATR
    geosimg.py extract GEOS.ATR "My Letter" letter.cvt
    geosimg.py add GEOS.ATR game.cvt
    geosimg.py add --replace GEOS.ATR game.cvt
    geosimg.py delete GEOS.ATR "Old Game"
    geosimg.py check GEOS.ATR

## d64cvt: C64 GEOS software

Most GEOS software comes on C64 disk images (.d64). Fonts and documents work; programs that use the C64's
hardware don't.

    d64cvt.py list apps.d64
    d64cvt.py extract apps.d64 out/
    d64cvt.py extract apps.d64 out/ "geoPaint"

## md2geowrite: Markdown to geoWrite

Makes a geoWrite document (this one was made so). Pictures need Pillow (pip install pillow).

    md2geowrite.py notes.md
    md2geowrite.py notes.md --name "My Notes"

## mkbigatr: a new GEOS disk

Builds an ATR that boots GEOS. Needs dir2atr and a GEOS build (GEOS_BIGSIO.XEX: make bigsio in geos-atari).

    mkbigatr.py --xex GEOS_BIGSIO.XEX -o NEW.ATR
    mkbigatr.py --xex GEOS_BIGSIO.XEX -o NEW.ATR *.cvt
