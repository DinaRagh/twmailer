CXX := g++
CXXFLAGS := -std=c++14 -Wall -Wextra -pedantic -O2
LDAP_LIBS := -lldap -llber

.PHONY: all clean
all: twmailer-server twmailer-client

twmailer-server: server.cpp
	$(CXX) $(CXXFLAGS) -o $@ $< $(LDAP_LIBS)

twmailer-client: client.cpp
	$(CXX) $(CXXFLAGS) -o $@ $<

clean:
	rm -f twmailer-server twmailer-client
