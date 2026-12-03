# The rows of a bus log of the emulator that reach the bridge through the
# FPGA's way into RAM of the Tang Nano 20K, unpaired (asc_ram_bridge.sv):
# first the FPGA's pairing write, which a bridge of v1 answers with ERROR,
# then every row but those the RAM server answers itself: the accesses to
# the SDRAM, from `low` to 8 MB, the amount of RAM and the two test
# registers, and a NEXT with no fetch before it. A NEXT goes to the bridge
# as NEXT only when the bridge made the last fetch; after a fetch from the
# SDRAM the server sends it as a fetch with its address. `low` is eight
# hex digits in lower case, as the addresses of the log are, so the
# addresses compare as strings.
BEGIN {
    FS = ","
    OFS = ","
    bridge_fetched = 0
}

NR == 1 {
    print
    print "write,k,4,00fe0000,a5010080,1"
    next
}

{
    in_sdram = $4 "" >= low "" && $4 "" < "00800000"
    is_reg = $4 == "00ff0008" || $4 == "00ff0030" || $4 == "00ff0084"
    is_server = in_sdram || is_reg || ($1 == "next" && $6 == 4)
    if ($1 == "fetch" || $1 == "next") {
        if ($1 == "next" && !is_server && !bridge_fetched) {
            $1 = "fetch"
        }
        bridge_fetched = !is_server
    }
    if (!is_server) {
        print
    }
}
