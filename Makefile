# Compilador y opciones
CXX = g++
CXXFLAGS = -std=c++17 -O2 -pthread -Wall -Wextra

# Archivo ejecutable
TARGET = doom

# Regla principal: compila el programa
all: $(TARGET)

$(TARGET): doom.cpp
	$(CXX) $(CXXFLAGS) doom.cpp -o $(TARGET)

# Regla para limpiar archivos generados
clean:
	rm -f $(TARGET)
