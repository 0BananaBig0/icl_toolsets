Module Bridge {
 TMSPort mode;
 ToTMSPort forward { Source mode; }
 ClockPort clk;
 ToTRSTPort startup;
 DataInPort bus[1:3];
}
