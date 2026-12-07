# Built with the alefc produced by the top-level `make` (build/alefc),
# not the system cc. Run `make -C ../..` first if it doesn't exist.
OBJEXT = .o
BINEXT =
ALEFC = ../../build/alefc
CFLAGS = -g

cpm: cpm$(OBJEXT)
	$(ALEFC) $(LIBS) cpm$(OBJEXT) -o cpm$(BINEXT)

cpm$(OBJEXT): cpm.c $(ALEFC)
	$(ALEFC) -c $(CFLAGS) cpm.c -o cpm$(OBJEXT)

$(ALEFC):
	$(MAKE) -C ../.. build/alefc

clean:
	$(RM) cpm$(OBJEXT) cpm$(BINEXT)
