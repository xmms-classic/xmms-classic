# Optional developer commands for Meson profiles (docs/dev-profiles.md).
# Run `just` or `just --list` to list commands.
set shell := ["sh", "-eu", "-c"]
set positional-arguments

# List available commands.
default:
    @just --list

# Report missing required tools/dependencies and optional recommendations.
doctor:
    @sh tools/dev-just.sh doctor

# Configure a Meson development profile under build/<profile> (debug default).
setup profile="debug":
    @sh tools/dev-just.sh setup "$1"

# Build a Meson profile through the bounded shared scheduler (debug default).
build profile="debug":
    @sh tools/dev-just.sh build "$1"

# Build and launch the Meson player with this worktree's development profile.
run *args:
    @sh tools/dev-just.sh run "$@"

# Clean generated artifacts in one Meson profile build directory.
clean profile="debug":
    @sh tools/dev-just.sh clean "$1"

# Remove known profile build directories under build/.
distclean:
    @sh tools/dev-just.sh distclean
