"""Use the ignored simulator address as a factory default for this build."""
from pathlib import Path
from ipaddress import IPv4Address

Import("env")
path = Path(".pio/tablet")
if path.exists():
    address = IPv4Address(path.read_text().strip().split(":")[0])
    env.Append(CPPDEFINES=[("TABLET_DEFAULT", env.StringifyMacro(str(address)))])
