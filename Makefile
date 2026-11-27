CXX = g++ und CXXFLAGS = -std=c++17 -Wall -Wextra -Wpedantic -g.

TARGET = twmailer-client
SOURCE = client.cpp

all: $(TARGET)

$(TARGET): $(SOURCE)
	$(CXX) $(CXXFLAGS) $(SOURCE) -o $(TARGET)

clean:
	rm -f $(TARGET)

.PHONY: all clean
