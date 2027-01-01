"""Short inputs that can change a run's measurements or the reports based on them."""
from pathlib import Path
import struct
from unittest.mock import mock_open, patch

from winplay import fault_record, memory, room
from winplay.player import device, way_files
from winplay.tests.support import check, put_back, scratch_folder


@check
def boundary_signal_mask():
    """A missing thread mask tells us nothing about the signals left open."""
    out = {"lines": []}
    fault_record.whose_thread(out, [{"id": 1}], {1: ("worker", None)})
    assert "unknown" in out["lines"][-1] and "open" not in out["lines"][-1], out


@check
def boundary_address_space():
    """Count just the lower half of a mapping straddling 4 GB."""
    with patch("builtins.open", mock_open(read_data="fff00000-100100000 r--p\n")):
        assert room.read_room(1) == (1, 4095)


@check
def boundary_restore_none():
    """An absent attribute differs from an attribute set to None."""
    class Owner:
        value = None
    with put_back(Owner):
        del Owner.value
    assert Owner.value is None


@check
def boundary_watch_number():
    """Decimal offsets may start with zero."""
    got, bad = memory.watch_specs(["g_example+01"])
    assert not bad and got[0][2] == [("+", 1)]


@check
def boundary_control_byte():
    """The byte after a control's flags belongs to another field."""
    got, bad = memory.watch_specs([device.device_specs()["control flags"]])
    assert not bad and struct.unpack_from(memory.WATCH_KINDS[got[0][3]], bytes([1, 2, 0, 0])) == (1,)


@check
def boundary_route_down():
    """A descent needs two points to give the slope's direction."""
    with scratch_folder() as folder:
        path = Path(folder) / "short.txt"
        path.write_text("deck 1 0 0 0 2 2 2\ndeck 1 post 1 1 1\ndeck 1 down 0 0 0\n")
        try:
            way_files.read_ways(path)
        except ValueError as error:
            assert "down" in str(error)
        else:
            raise AssertionError("accepted one point for the slope")
