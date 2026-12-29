# waynet

`waynet` is an opinionated replacement for Waybar's `waybar-network` module,
written in C23.

## Main Differences

- Main configuration is compiled into the final executable like dwm.
- Supports network-specific active upload/download speeds.
- Uses libmnl instead of libnl for network operations.
