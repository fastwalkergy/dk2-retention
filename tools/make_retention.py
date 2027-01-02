import argparse
import os

from retention_gen.config import GAME_DATA, MOD_ROOT
from retention_gen.generator import generate_animations
from retention_gen.rifle import validate_rifle_files
from retention_gen.validate import validate_melee_files


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--data", default=GAME_DATA)
    ap.add_argument("--zip", default=None)
    args = ap.parse_args()
    zip_path = args.zip or os.path.join(args.data, "animations", "khm", "data_store.zip")
    out_dir = os.path.join(MOD_ROOT, "mod", "animations", "khm", "retention")
    generate_animations(zip_path, out_dir)
    errors = validate_melee_files(out_dir)
    if errors:
        raise SystemExit("melee pose validation failed:\n" + "\n".join(errors))
    print("melee pose validation passed")
    errors = validate_rifle_files(out_dir)
    if errors:
        raise SystemExit("rifle pose validation failed:\n" + "\n".join(errors))
    print("rifle pose validation passed")


if __name__ == "__main__":
    main()
