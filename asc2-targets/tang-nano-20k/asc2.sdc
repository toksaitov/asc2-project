# The clock of the chip is one of two, by the key S1: the clock from the
# bridge, 37.5 MHz after power-up, or the 27 MHz of the board divided by 2.
# The period asked for it is 40 ns; routed, both builds reach more than
# 50 MHz, as the Readme gives.
create_clock -name clk -period 40.000 [get_nets {clk}]

# The 199.8 MHz of the PLL, for the delays of the pins. The 27 MHz of the
# board, for the keys, has the speed that `apio.ini` asks of every other
# clock.
create_clock -name pll_clk -period 5.005 [get_nets {pll_clk}]
