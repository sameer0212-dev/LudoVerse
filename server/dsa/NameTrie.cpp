#include "NameTrie.h"
#include <fstream>

using namespace std;

NameTrie::NameTrie() : root(new TrieNode()), nameCount(0) {}

NameTrie::~NameTrie() { deleteNodes(root); }

// Deletes a node and everything below it (post-order: children first).
void NameTrie::deleteNodes(TrieNode* node) {
    if (node == nullptr) return;
    for (int i = 0; i < TrieNode::CHILD_COUNT; i++) deleteNodes(node->children[i]);
    delete node;
}

// 'A'..'Z' become 'a'..'z'; every other byte stays the same.
unsigned char NameTrie::toLowerByte(char character) {
    unsigned char byte = (unsigned char)character;
    if (byte >= 'A' && byte <= 'Z') byte = (unsigned char)(byte - 'A' + 'a');
    return byte;
}

string NameTrie::trimSpaces(const string& text) {
    const char* spaceCharacters = " \t\r\n";
    size_t firstCharacter = text.find_first_not_of(spaceCharacters);
    if (firstCharacter == string::npos) return "";
    size_t lastCharacter = text.find_last_not_of(spaceCharacters);
    return text.substr(firstCharacter, lastCharacter - firstCharacter + 1);
}

// ------------------------------------------------------------ insert / search
bool NameTrie::insert(const string& name) {
    string cleanName = trimSpaces(name);
    if (cleanName.empty() || (int)cleanName.size() > MAX_NAME_BYTES) return false;

    // Walk down one character at a time, creating missing nodes on the way.
    TrieNode* current = root;
    for (char character : cleanName) {
        unsigned char slot = toLowerByte(character);
        if (current->children[slot] == nullptr) current->children[slot] = new TrieNode();
        current = current->children[slot];
    }
    if (current->isEndOfName) return false;   // duplicate ("ali" and "Ali" count as the same name)

    current->isEndOfName = true;
    current->fullName = cleanName;
    nameCount++;
    return true;
}

const TrieNode* NameTrie::findNode(const string& text) const {
    const TrieNode* current = root;
    for (char character : text) {
        current = current->children[toLowerByte(character)];
        if (current == nullptr) return nullptr;   // no saved name continues this way
    }
    return current;
}

bool NameTrie::contains(const string& name) const {
    string cleanName = trimSpaces(name);
    if (cleanName.empty()) return false;
    const TrieNode* endNode = findNode(cleanName);
    return endNode != nullptr && endNode->isEndOfName;
}

vector<string> NameTrie::findNamesWithPrefix(const string& prefix, int maxResults) const {
    vector<string> results;
    if (prefix.empty() || maxResults <= 0) return results;

    // Step 1: follow the prefix down the Trie.
    const TrieNode* prefixNode = findNode(prefix);
    if (prefixNode == nullptr) return results;    // nobody's name starts like this

    // Step 2: every name below that node starts with the prefix. Collect them.
    collectNames(prefixNode, results, maxResults);
    return results;
}

// Depth-first search. Children are visited in slot order (space, digits, a, b, c ...),
// so the names come out alphabetically: "Ali", "Ali Khan", "Ali Raza", "Alina".
void NameTrie::collectNames(const TrieNode* node, vector<string>& results, int maxResults) const {
    if (node == nullptr || (int)results.size() >= maxResults) return;
    if (node->isEndOfName) results.push_back(node->fullName);
    for (int i = 0; i < TrieNode::CHILD_COUNT; i++) {
        if ((int)results.size() >= maxResults) return;   // stop early: we have enough
        collectNames(node->children[i], results, maxResults);
    }
}

// ------------------------------------------------------------ names.txt
int NameTrie::loadNamesFromFile(const string& filePath) {
    ifstream nameFile(filePath);
    if (!nameFile) return 0;                 // file does not exist yet: nothing to load

    int addedCount = 0;
    string line;
    while (getline(nameFile, line)) {
        if (insert(line)) addedCount++;      // insert() skips blank lines and duplicates
    }
    return addedCount;
}

bool NameTrie::appendNameToFile(const string& filePath, const string& name) {
    string cleanName = trimSpaces(name);
    if (cleanName.empty()) return false;

    // If someone edited the file by hand and the last line has no line break,
    // add one first so the new name does not get glued onto the old one.
    bool needsLineBreakFirst = false;
    {
        ifstream existingFile(filePath, ios::binary);
        if (existingFile) {
            existingFile.seekg(0, ios::end);
            if (existingFile.tellg() > 0) {
                existingFile.seekg(-1, ios::end);
                char lastCharacter = 0;
                existingFile.get(lastCharacter);
                needsLineBreakFirst = (lastCharacter != '\n');
            }
        }
    }

    ofstream nameFile(filePath, ios::app);   // ios::app = always write at the end
    if (!nameFile) return false;
    if (needsLineBreakFirst) nameFile << '\n';
    nameFile << cleanName << '\n';
    return (bool)nameFile;
}
