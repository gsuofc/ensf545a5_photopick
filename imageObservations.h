#ifndef IMAGEOBSERVATIONS_H
#define IMAGEOBSERVATIONS_H

#include <vector>
#include <string>

class imageObservations {
	public:
		imageObservations();
		~imageObservations();
		void addObservation(double xLeft, double yLeft, double xRight, double yRight, int hapticMode);
		void clearObservations();
		int getNumObservations() { return leftImageObservations.size(); };
		double getLeftObservationX(int index) { return leftImageObservations[index].first; };
		double getLeftObservationY(int index) { return leftImageObservations[index].second; };
		double getRightObservationX(int index) { return rightImageObservations[index].first; };
		double getRightObservationY(int index) { return rightImageObservations[index].second; };
		int saveToFile(const std::string& filename);
		int loadFromFile(const std::string& filename);
	private:
		std::vector<std::pair<double, double>> leftImageObservations;
		std::vector<std::pair<double, double>> rightImageObservations;
		std::vector<int> hapticModes;
};

#endif