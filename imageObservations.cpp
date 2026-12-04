#include "imageObservations.h"
#include <fstream>
#include <iostream>

imageObservations::imageObservations() {
	// Constructor
}
imageObservations::~imageObservations() {
	// Destructor
}

void imageObservations::addObservation(double xLeft, double yLeft, double xRight, double yRight, int hapticMode) {
	leftImageObservations.push_back(std::make_pair(xLeft, yLeft));
	rightImageObservations.push_back(std::make_pair(xRight, yRight));
	hapticModes.push_back(hapticMode);
}

void imageObservations::clearObservations() {
	leftImageObservations.clear();
	rightImageObservations.clear();
	hapticModes.clear();
}

int imageObservations::saveToFile(const std::string& filename) {
	std::ofstream outFile(filename);
	if (!outFile.is_open()) {
		std::cerr << "Error opening file for writing: " << filename << std::endl;
		return 0;
	}
	for (size_t i = 0; i < leftImageObservations.size(); ++i) {
		outFile << leftImageObservations[i].first << " "
				<< leftImageObservations[i].second << " "
				<< rightImageObservations[i].first << " "
				<< rightImageObservations[i].second << " "
				<< hapticModes[i] << std::endl;
	}
	outFile.close();
	return 1;
}

int imageObservations::loadFromFile(const std::string& filename) {
    std::ifstream inFile(filename);
    if (!inFile.is_open()) {
        std::cerr << "Error opening file for reading: " << filename << std::endl;
        return 0;
    }

    double xLeft, yLeft, xRight, yRight;
    int hapticMode;

    while (inFile >> xLeft >> yLeft >> xRight >> yRight >> hapticMode) {
        addObservation(xLeft, yLeft, xRight, yRight, hapticMode);
    }

    inFile.close();
    return 1;
}