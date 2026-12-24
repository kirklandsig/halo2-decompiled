"""Where the game's variables are in the retail image.

config/globals.csv has a row for each variable whose address is known and whose
name in src/ does not say it: address (hex) and name, lowest address first. A
variable nobody has named yet is called g_<address> in src/ and needs no row.
check.py reads the addresses to verify the fields of a matching function that
refer to a variable; the port's link tools read them to find what lies beside
what in the console's image."""
import csv
import os
import re

GLOBALS_CSV = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'config', 'globals.csv')
# a variable named for its retail address
ADDRESSED_GLOBAL = re.compile(r'g_([0-9a-f]{5,8})')


def read_globals(path=GLOBALS_CSV):
    """{name: address} of config/globals.csv."""
    with open(path, newline='', encoding='utf-8') as f:
        return {row['name']: int(row['address'], 16) for row in csv.DictReader(f)}


def write_globals(addresses, path=GLOBALS_CSV):
    """Writes {name: address} as config/globals.csv, lowest address first."""
    with open(path, 'w', newline='', encoding='utf-8') as f:
        f.write('address,name\n')
        f.writelines(f'{address:08x},{name}\n' for name, address in sorted(addresses.items(), key=lambda i: (i[1], i[0])))


def global_address(name, table):
    """A variable's retail address by table (read_globals) or by its name, g_<address>, else None."""
    if name in table:
        return table[name]
    m = ADDRESSED_GLOBAL.fullmatch(name)
    return int(m.group(1), 16) if m else None
