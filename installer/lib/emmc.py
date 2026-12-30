# SPDX-License-Identifier: Apache-2.0
# Copyright The bb2droid Authors
"""The installation on the internal storage (fork; docs/emmc-install.md), the parts that run on the computer.

Android's images are four files in BB10's data partition, /var/bb2droid/emmc/{system,vendor,userdata,firmware}.img,
written through the phone by installer/phone/emmc.sh. A fifth, marker.img (1 MiB), carries the boot chooser's markers:
its first sector, written on the phone, holds the secret key of the markers (state/marker.key, which never leaves the
phone); Android writes its tokens into the next sectors, and the chooser reads them at the next start of BB10
(bb10/boot-chooser/README.md, "Markers on the internal storage"). bb10/emmc-map on the phone says which eMMC sectors hold them
and proves it by reading them back. The kernel finds the files through that map, which travels in the boot bundle's
ramdisk: a release's eMMC bundle carries an empty slot for it (android/ramdisk/mk-q20-ramdisk.py --emmc-map-slot),
and fill_slot() puts the phone's map there.

The map reaches the computer as records (emmc.sh map): every line in its one allowed form, rebuilt here in emmc-map's
own format and accepted only when its CRC-32 and its SHA-256 are the ones the phone computed of the map it wrote.
"""
import hashlib
import struct
import zlib

MIB = 1 << 20
FILES = ('system', 'vendor', 'userdata', 'firmware', 'marker')
FIRMWARE_BYTES = 3 * MIB
MARKER_BYTES = MIB
# user0, BB10's data partition (docs/research/emmc.md): its first sector is the same on every Classic seen, and
# emmc-map verify proves it on the phone. It ends where the eMMC ends, and that is not the same everywhere: the chips
# seen have 30777344 and 30535680 sectors. The larger is also where the kernel's write fence ends (patch 0081), so a
# partition that ends later is refused. q20-emmc-init compares the end with the size of the chip Linux finds.
USER0_FIRST = 2883584
USER0_END_MAX = 30777344
MAP_HEADER = 'BB2DROID-EMMC-MAP 1'
MAP_SLOT_LINE = b'BB2DROID-EMMC-MAP-SLOT 1\n'
# The size of that slot, and how many extents the q20-emmc-init of the same bundle takes from the map in it
# (MAX_EXTENTS there). How many pieces a phone's file system cuts the files into is not ours to choose: 93 on one Q10,
# 1682 on another. The slot of releases up to Naples 0.2.1 held 16 KiB and their init 256 extents; a bundle says by the
# size of its slot which of the two it is, so such a release is still filled as before.
MAP_SLOTS = {16384: 256, 524288: 8192}
MAP_SLOT_BYTES = max(MAP_SLOTS)
# writes go in runs of this many MiB; each is read back on the phone, and a run already there is not sent again
RUN_MIB = 64
DEFAULT_USERDATA_GIB = 4
MIN_USERDATA_GIB = 1
MAX_USERDATA_GIB = 12
# The kernel's write fence takes at most Q20_EMMC_MAX_EXTENTS allow entries, and q20-emmc-init writes one for each
# extent of the files Android writes, userdata and marker. More, and the fence refuses the rest: Android does not
# start. Patch 0155 made the table 64 entries, patch 0170 256, patch 0172 4096. The installer assumes the smallest, 64,
# unless the release says how many its kernel takes (Installer.fence_entries). A host test checks that no kernel of the
# series takes fewer.
FENCE_ENTRIES = 64
WRITABLE = ('userdata', 'marker')
# BB10's file system stores a large file in pieces of about 124 MiB (6 GiB of userdata made 53 extents on a phone, about
# 116 MiB each). Plans count with less, so that they do not promise what the phone then does not give.
PIECE_ESTIMATE_MIB = 112
# what is left free in BB10's data partition after the files: BB10 needs room of its own
KEEP_FREE_KIB = 1024 * 1024

# the payload blob of a boot bundle (bb10/loader/pack-bundle.py, bb10/payload/make-payload.py)
_HDR, _O_MAGIC0, _O_MAGIC1, _O_FILE, _O_SUM = 0x200, 0x004, 0x008, 0x014, 0x01C
_O_ENTRY, _O_R2, _O_NSEG, _O_SEG, _O_RT = 0x074, 0x080, 0x084, 0x0C0, 0x180
_MAGIC0, _MAGIC1, _MAX_SEG = 0x48443242, 0x424F4C42, 8
_M32 = 0xFFFFFFFF
# a newc cpio header is 110 bytes; "emmc.map" and its zero byte, padded to 4, end where the slot's data begins
_CPIO_NAME = b'emmc.map\0'
_CPIO_BEFORE = 110 + len(_CPIO_NAME) + (-(110 + len(_CPIO_NAME)) % 4)


class MapError(Exception):
    pass


def file_bytes(sizes):
    """The size of each file: {name: bytes} for system, vendor and userdata, the firmware area and the marker file."""
    out = dict(sizes)
    out['firmware'] = FIRMWARE_BYTES
    out['marker'] = MARKER_BYTES
    return out


def user0_known(first, sectors):
    """Is this BB10's data partition, on an eMMC that the kernel's write fence covers to its end?"""
    return first == USER0_FIRST and 0 < sectors <= USER0_END_MAX - USER0_FIRST


def map_from_records(records):
    """The map text (bytes) rebuilt from the records of `emmc.sh map`, checked against the CRC-32 and SHA-256 the
    phone gave. Raises MapError when they differ or a record is missing."""
    lines = [MAP_HEADER]
    names = []
    extents = 0
    crc = digest = None
    for step, fields in records.all:
        if step == 'emmc-device':
            if len(lines) != 1:
                raise MapError('a second device line')
            if not user0_known(int(fields['offset']), int(fields['size'])):
                raise MapError('the map is of another partition')
            lines.append('device /dev/emmc/user0 offset %s size %s' % (fields['offset'], fields['size']))
        elif step == 'emmc-mfile':
            if fields['name'] not in FILES or fields['name'] in names or extents:
                raise MapError('a file line out of place')
            names.append(fields['name'])
            lines.append('file %s.img bytes %s inplace %s' % (fields['name'], fields['bytes'], fields['inplace']))
        elif step == 'emmc-extent':
            if fields['name'] not in names:
                raise MapError('an extent of a file the map does not list')
            extents += 1
            lines.append('extent %s.img %s %s %s' % (fields['name'], fields['first'], fields['sector'],
                                                     fields['sectors']))
        elif step == 'emmc-map-crc':
            crc = (fields['crc32'], int(fields['extents']))
        elif step == 'emmc-map' and 'sha256' in fields:
            digest = fields['sha256']
    if len(lines) < 2 or tuple(names) != FILES or crc is None or digest is None:
        raise MapError('the map is incomplete')
    text = ''.join(line + '\n' for line in lines)
    computed = '%08x' % (zlib.crc32(text.encode('ascii')) & _M32)
    text += 'crc32 %s\n' % computed
    data = text.encode('ascii')
    if crc != (computed, extents) or hashlib.sha256(data).hexdigest() != digest:
        raise MapError('the map rebuilt here is not the one the phone wrote')
    return data


def extents(text):
    """How many pieces the files of a map lie in, all together."""
    return sum(1 for line in text.decode('ascii').splitlines() if line.startswith('extent '))


def fits(text, slot):
    """Does a boot bundle with a map slot of `slot` bytes start with this map: it is shorter than the slot, and its
    extents are no more than the init of such a bundle takes."""
    return len(text) < slot and extents(text) <= MAP_SLOTS[slot]


def fence_entries(text):
    """The allow entries the map needs in the kernel's write fence: the extents of userdata and marker."""
    names = tuple(name + '.img' for name in WRITABLE)
    return sum(1 for line in text.decode('ascii').splitlines()
               if line.startswith('extent ') and line.split()[1] in names)


def fence_estimate(userdata, entries_now=None, userdata_now=0):
    """How many fence entries userdata of <userdata> bytes and the marker file will need, as a plan: the extents there
    are now (entries_now, counted from the map, userdata_now bytes of userdata) and pieces of PIECE_ESTIMATE_MIB for
    the rest, plus one when an extent may be cut where the file grows; without a map, the whole file in such pieces
    and one for the marker file."""
    piece = PIECE_ESTIMATE_MIB * MIB
    if entries_now is None:
        return -(-userdata // piece) + 1
    added = userdata - userdata_now
    return entries_now + (-(-added // piece) + 1 if added > 0 else 0)


def map_sizes(text):
    """{name: bytes} of the file lines of a map."""
    out = {}
    for line in text.decode('ascii').splitlines():
        words = line.split()
        if len(words) == 6 and words[0] == 'file':
            out[words[1][:-len('.img')]] = int(words[3])
    return out


def _u32(data, at):
    return struct.unpack_from('<I', data, at)[0]


def _rol1(value):
    return ((value << 1) | (value >> 31)) & _M32


def _blob_sum(blob):
    h = 0
    for at in range(0, len(blob), 4):
        if _O_RT <= at < _HDR:
            continue
        h = (_rol1(h) + (0 if at == _O_SUM else _u32(blob, at))) & _M32
    return h


def _seg_sum(data):
    data = bytes(data) + bytes(-len(data) % 4)
    h = 0
    for at in range(0, len(data), 4):
        h = (_rol1(h) + _u32(data, at)) & _M32
    return h


def slot_of(bundle):
    """(where the map slot of a boot bundle begins, its size). Raises MapError when there is no empty slot of a size
    known here."""
    if bundle.count(MAP_SLOT_LINE) != 1:
        raise MapError('the boot bundle has no map slot, or more than one')
    at = bundle.index(MAP_SLOT_LINE)
    head = at - _CPIO_BEFORE
    sizes = {b'%08X' % size: size for size in MAP_SLOTS}
    if head < 0 or bundle[head:head + 6] != b'070701' or bundle[head + 54:head + 62] not in sizes \
            or bundle[head + 110:head + 110 + len(_CPIO_NAME)] != _CPIO_NAME:
        raise MapError('the map slot is not the file emmc.map of a cpio archive')
    slot = sizes[bundle[head + 54:head + 62]]
    if bundle[at:at + slot] != MAP_SLOT_LINE + bytes(slot - len(MAP_SLOT_LINE)):
        raise MapError('the map slot of the boot bundle is not empty')
    return at, slot


def fill_slot(bundle, text):
    """The boot bundle with `text` (a map) in its map slot, and the checksums of the ramdisk segment and of the
    blob recomputed as bb10/loader checks them. Nothing else changes, the length included."""
    at, slot = slot_of(bundle)
    head = at - _CPIO_BEFORE
    if not text.startswith((MAP_HEADER + '\n').encode()) or not fits(text, slot) or b'\0' in text:
        raise MapError('not a map that fits the slot')
    if len(bundle) < _HDR + 4 or _u32(bundle, _O_MAGIC0) != _MAGIC0 or _u32(bundle, _O_MAGIC1) != _MAGIC1:
        raise MapError('not a boot bundle')
    size = _u32(bundle, _O_FILE)
    blob = bytearray(bundle[:size])
    if size < _HDR + 4 or size & 3 or _blob_sum(blob) != _u32(blob, _O_SUM):
        raise MapError('the header of the boot bundle does not check')
    count = _u32(blob, _O_NSEG)
    if count > _MAX_SEG:
        raise MapError('the boot bundle lists too many segments')
    out = bytearray(bundle)
    offset = size
    for index in range(count):
        dst, length, checksum = struct.unpack_from('<III', blob, _O_SEG + 16 * index)
        if _seg_sum(bundle[offset:offset + length]) != checksum:
            raise MapError('a segment of the boot bundle does not check')
        if offset <= head and at + slot <= offset + length:
            if dst in (_u32(blob, _O_ENTRY), _u32(blob, _O_R2)):
                raise MapError('the map slot is not in the ramdisk segment')
            out[at:at + slot] = text + bytes(slot - len(text))
            struct.pack_into('<I', blob, _O_SEG + 16 * index + 8, _seg_sum(out[offset:offset + length]))
            struct.pack_into('<I', blob, _O_SUM, _blob_sum(blob))
            out[:size] = blob
            return bytes(out)
        offset += (length + 3) & ~3
    raise MapError('the map slot lies in no segment of the boot bundle')


def runs(size):
    """The runs an image of `size` bytes (a multiple of 1 MiB) is written in: [(id, first MiB, MiB)]."""
    mib = size // MIB
    return [(index, first, min(RUN_MIB, mib - first)) for index, first in enumerate(range(0, mib, RUN_MIB))]


def run_hashes(path, size):
    """SHA-256 of each run of the image at `path`."""
    out = []
    with open(path, 'rb') as image:
        for _index, _first, mib in runs(size):
            digest = hashlib.sha256()
            for _ in range(mib):
                digest.update(image.read(MIB))
            out.append(digest.hexdigest())
    return out


def run_chunks(path, first, mib):
    """The bytes of one run, in 1 MiB pieces."""
    with open(path, 'rb') as image:
        image.seek(first * MIB)
        for _ in range(mib):
            yield image.read(MIB)
