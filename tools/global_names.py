"""Resolve retail addresses of globals for the checker and port linker.

read_globals reads config/globals.csv. global_address also recognizes g_<hex>.
"""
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


def global_address(name, table):
    """A variable's retail address by table (read_globals) or by its name, g_<address>, else None."""
    if name in table:
        return table[name]
    m = ADDRESSED_GLOBAL.fullmatch(name)
    return int(m.group(1), 16) if m else None
