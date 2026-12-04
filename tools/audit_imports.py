"""Audit Win32 PE imports against android/host/*.c WINAPI_EXPORT registrations."""
import argparse
import json
import re
import sys
from pathlib import Path

WINAPI_EXPORT_RE = re.compile(r"WINAPI_EXPORT\s*\(\s*\w+\s*,\s*([A-Za-z0-9_]+)\s*,")
WINAPI_EXPORT_AS_RE = re.compile(
    r'WINAPI_EXPORT_AS\s*\(\s*\w+\s*,\s*\w+\s*,\s*"([^"]+)"\s*,\s*(\d+)\s*,'
)


def scan_host_exports(host_dir):
    """Return sorted set of Win32 function names and ordinals registered in host_dir/*.c."""
    implemented = set()
    for c_file in sorted(Path(host_dir).glob("*.c")):
        text = c_file.read_text(encoding="utf-8", errors="replace")
        for match in WINAPI_EXPORT_RE.finditer(text):
            implemented.add(match.group(1))
        for match in WINAPI_EXPORT_AS_RE.finditer(text):
            implemented.add(match.group(1))
            if int(match.group(2)) > 0:
                implemented.add(f"ord_{match.group(2)}")
    return sorted(implemented)


def parse_pe_imports(pe_path):
    """Return {dll_name: [func_name_or_ordinal, ...]} using pefile."""
    import pefile  # noqa: PLC0415

    pe = pefile.PE(str(pe_path), fast_load=True)
    pe.parse_data_directories(directories=[pefile.DIRECTORY_ENTRY["IMAGE_DIRECTORY_ENTRY_IMPORT"]])
    imports = {}
    for entry in getattr(pe, "DIRECTORY_ENTRY_IMPORT", []):
        dll = entry.dll.decode("ascii", errors="replace")
        funcs = []
        for imp in entry.imports:
            if imp.name:
                funcs.append(imp.name.decode("ascii", errors="replace"))
            else:
                funcs.append(f"ord_{imp.ordinal}")
        imports[dll] = funcs
    return imports


def audit_pe(pe_paths, implemented):
    """Cross-reference PE imports against implemented host exports."""
    impl_set = set(implemented)
    results = {}
    for pe_path in pe_paths:
        dll_map = parse_pe_imports(pe_path)
        per_dll = {}
        for dll, funcs in sorted(dll_map.items()):
            impl = [f for f in funcs if f in impl_set]
            missing = [f for f in funcs if f not in impl_set]
            per_dll[dll] = {
                "total": len(funcs),
                "implemented": len(impl),
                "missing": len(missing),
                "missing_names": missing,
            }
        results[Path(pe_path).name] = per_dll
    return results


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("pe_files", nargs="*", type=Path, help="PE files to audit")
    parser.add_argument("--host-dir", type=Path, default=Path("android/host"))
    parser.add_argument("--scan-host-only", type=Path, default=None)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(argv)

    if args.scan_host_only is not None:
        impl = scan_host_exports(args.scan_host_only)
        out = {"implemented_count": len(impl), "implemented": impl}
        print(json.dumps(out, indent=2) if args.json else f"Implemented: {len(impl)}")
        return 0

    impl = scan_host_exports(args.host_dir)
    if not args.pe_files:
        print("ERROR: provide PE files or --scan-host-only", file=sys.stderr)
        return 2

    audit = audit_pe(args.pe_files, impl)
    if args.json:
        print(json.dumps({"implemented_count": len(impl), "pe": audit}, indent=2))
    else:
        for pe_name, dlls in audit.items():
            print(f"=== {pe_name} ===")
            for dll, info in dlls.items():
                print(f"  {dll}: {info['implemented']}/{info['total']} implemented ({info['missing']} missing)")
    return 0


if __name__ == "__main__":
    sys.exit(main())
