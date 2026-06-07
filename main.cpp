#include <iostream>
#include <Windows.h>
#include <fstream>
#include <vector>
#include <filesystem>
#include <iomanip>
size_t* totalSamples = new size_t;
std::vector<int16_t> audioBuffer;
uint32_t dataSize = 0;
#pragma pack(push, 1)
// read only the mandatory top-level RIFF wrapper
struct RiffContainer {
	char     chunkID[4];   // "RIFF"
	uint32_t chunkSize;    // overall file size minus 8
	char     format[4];    // "WAVE"
};

// dynamic container for the format parameters once located
struct WavAudioProps {
	uint16_t audioFormat;
	uint16_t numChannels;
	uint32_t sampleRate;
	uint32_t byteRate;
	uint16_t blockAlign;
	uint16_t bitsPerSample;
};
#pragma pack(pop)


std::vector<char> readBytes(const std::filesystem::path& filePath) {
	std::ifstream file(filePath, std::ios::binary);

	if (!file.is_open()) {
		throw std::runtime_error("oopsie daisy couldnt open ts!");
	}

	size_t fileSize = std::filesystem::file_size(filePath);

	std::vector<char> buffer(fileSize);

	if (fileSize > 0) {
		file.read(buffer.data(), fileSize);
	}
	return buffer;
}
int main() {
	std::string droppedPath;
	while (droppedPath.empty()) {
		std::cout << "Drop a file here: ";

		std::getline(std::cin, droppedPath);
	}
	if (!droppedPath.empty() && droppedPath.front() == '"' && droppedPath.back() == '"') {
		droppedPath = droppedPath.substr(1, droppedPath.size() - 2);
	}
	std::vector<char> byteData = readBytes(droppedPath);
	/*for (int i = 0; i < byteData.size(); i++) {  printing byte data for this lol just a test
		std::cout << std::hex << std::setw(2) << std::setfill('0') << (static_cast<unsigned char>(byteData[i]) & 0xFF) << " ";
	}*/
	std::string wavFile = droppedPath;
	std::ifstream file(wavFile, std::ios::binary);
	if (!file.is_open()) {
		std::cerr << "Error: Could not open file " << wavFile << std::endl;
		return 1;
	}
	RiffContainer riff;
	file.read(reinterpret_cast<char*>(&riff), sizeof(RiffContainer));

	if (std::string(riff.chunkID, 4) != "RIFF" || std::string(riff.format, 4) != "WAVE") {
		std::cerr << "Error: Not a valid RIFF/WAVE file container." << std::endl;
		return 1;
	}

	WavAudioProps props{};
	bool fmtFound = false;
	bool dataFound = false;

	char currentChunkID[4];
	uint32_t currentChunkSize = 0;
	while (file.read(currentChunkID, 4)) {
		file.read(reinterpret_cast<char*>(&currentChunkSize), 4);
		std::string chunkStr(currentChunkID, 4);

		if (chunkStr == "fmt ") {
			// read standard properties block
			file.read(reinterpret_cast<char*>(&props), sizeof(WavAudioProps));

			// if the chunk size dictates extra format bytes (e.g. size 18 or 40), jump past them
			int extraFormatBytes = currentChunkSize - sizeof(WavAudioProps);
			if (extraFormatBytes > 0) {
				file.seekg(extraFormatBytes, std::ios::cur);
			}
			fmtFound = true;
		}
		else if (chunkStr == "data") {
			dataSize = currentChunkSize;
			dataFound = true;
			break;
		}
		else {
			// skip stuff we dont need 
			file.seekg(currentChunkSize, std::ios::cur);
		}
	}

	if (!fmtFound || !dataFound) {
		std::cerr << "Error: Missing mandatory 'fmt ' or 'data' streams inside file." << std::endl;
		return 1;
	}

	std::cout << "--- Successfully Skipped JUNK Chunks ---" << std::endl;
	std::cout << "Audio Format    : " << (props.audioFormat == 1 ? "PCM" : "Non-PCM") << std::endl;
	std::cout << "Channels        : " << props.numChannels << std::endl;
	std::cout << "Sample Rate     : " << props.sampleRate << " Hz" << std::endl;
	std::cout << "Bits Per Sample : " << props.bitsPerSample << "-bit" << std::endl;
	std::cout << "Payload Size    : " << dataSize << " bytes" << std::endl;

	if (props.bitsPerSample == 16) {
		*totalSamples = currentChunkSize / sizeof(int16_t);
		audioBuffer.resize(*totalSamples);

		file.read(reinterpret_cast<char*>(audioBuffer.data()), currentChunkSize);
	}
	std::cout << "Successfully loaded " << *totalSamples << " samples into memory." << std::endl;
	Sleep(1000);
	int targetBits;
	int sampleFactor;
	std::cout << "enter target bits(4-16): ";
	std::cin >> targetBits;
	std::cout << std::endl;	
	std::cout << "enter sample factor (4-16):";
	std::cin >> sampleFactor;
	std::cout << std::endl;


	int shiftbits = 16 - targetBits; // 16 - 4 = 12

	int16_t heldSampleValue = 0;

	//float steps = std::pow(2.0f, targetBits);

	for (size_t sampleIdx = 0; sampleIdx < *totalSamples; ++sampleIdx) {


		if((sampleIdx / props.numChannels) % sampleFactor == 0){
			heldSampleValue = audioBuffer[sampleIdx];
		}

		int16_t crushedSample = (heldSampleValue >> shiftbits) << shiftbits; // right shift to discard lower bits, then left shift to restore original range but with lost precision

		audioBuffer[sampleIdx] = crushedSample;
	}

	std::string outputPath = "bitcrushed.wav";
	std::ofstream outFile(outputPath, std::ios::binary);

	if (!outFile.is_open()) {
		std::cerr << "Error: Could not create output file: " << outputPath << std::endl;
		return 1;
	}

	dataSize = static_cast<uint32_t>(audioBuffer.size() * sizeof(int16_t));
	uint32_t standardFmtSize = 16; // standard base PCM subchunk size


	RiffContainer newriff;
	std::memcpy(newriff.chunkID, "RIFF", 4);
	std::memcpy(newriff.format, "WAVE", 4);


	newriff.chunkSize = 4 + (8 + standardFmtSize) + (8 + dataSize); // "WAVE" + fmt chunk header + fmt chunk data + data chunk header + data chunk data

	outFile.write(reinterpret_cast<const char*>(&newriff), sizeof(RiffContainer));
	outFile.write("fmt ", 4);
	outFile.write(reinterpret_cast<const char*>(&standardFmtSize), 4);
	outFile.write(reinterpret_cast<const char*>(&props), sizeof(WavAudioProps));

	// write "data" subchunk id and the dynamic Audio Data Size payload
	outFile.write("data", 4);
	outFile.write(reinterpret_cast<const char*>(&dataSize), sizeof(dataSize));

	// write the raw bitcrushed audio sample buffer
	outFile.write(reinterpret_cast<const char*>(audioBuffer.data()), dataSize);

	//cleanup
	outFile.close();
	std::cout << "Successfully exported split-header file to: " << outputPath << std::endl;
	delete totalSamples;
	return 0;
}
