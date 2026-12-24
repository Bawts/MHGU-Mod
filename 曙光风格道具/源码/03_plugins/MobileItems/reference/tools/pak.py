"""Read one Zstandard member from the expected Switch Rise PAK version."""
import struct

from zstandard import ZstdDecompressor

HEADER = struct.Struct("<4sII")
ENTRY = struct.Struct("<3IQ7I")


def read_zstd_entry(path, index):
    with path.open("rb") as stream:
        if stream.seek(0, 2) < HEADER.size:
            raise ValueError(f"{path.name}: truncated PAK header")
        archive_size = stream.tell()
        stream.seek(0)
        magic, version, count = HEADER.unpack(stream.read(HEADER.size))
        table_end = HEADER.size + count * ENTRY.size
        if (magic, version) != (b"KPKA", 4) or table_end > archive_size:
            raise ValueError(f"{path.name}: expected a Switch Rise version 4 PAK")
        if not 0 <= index < count:
            raise ValueError(f"{path.name}: missing entry {index}")

        stream.seek(HEADER.size + ENTRY.size * index)
        _, _, _, start, stored, _, size, _, flags, _, _ = ENTRY.unpack(stream.read(ENTRY.size))
        if flags != 2 or not stored or not size or start < table_end or start + stored > archive_size:
            raise ValueError(f"{path.name}: entry {index} is not a supported Zstandard member")
        stream.seek(start)
        data = ZstdDecompressor().decompress(stream.read(stored), max_output_size=size)
        if len(data) != size:
            raise ValueError(f"{path.name}: entry {index} has an unexpected size")
        return data
