// NameTrie.h - a Trie (prefix tree) of player names.
// USED FOR: name autocomplete. When a player types "Ali", the browser asks the
// server for suggestions and the server walks this Trie to find every saved name
// that starts with "ali" (e.g. "Ali", "Ali Khan", "Ali Raza", "Alina").
//
// Idea: every node is one character. A name is a path from the root downwards.
// Names that share a beginning share the same nodes:
//
//   (root) -> a -> l -> i            "Ali" ends here
//                       |-> ' ' -> k -> h -> a -> n    "Ali Khan"
//                       |      `-> r -> a -> z -> a    "Ali Raza"
//                       `-> n -> a                     "Alina"
//
// Search is case-insensitive: the Trie path uses lowercase letters, and the end
// node remembers the name exactly as the player first typed it ("Ali Khan").
//
// The names are also saved in a text file (names.txt), one name per line, so
// the Trie can be rebuilt when the server restarts.
#ifndef LUDOVERSE_NAMETRIE_H
#define LUDOVERSE_NAMETRIE_H

#include <string>
#include <vector>

class TrieNode {
public:
    // One child slot for every possible byte value (0..255). This works for
    // letters, digits, spaces and also non-English (UTF-8) characters.
    static const int CHILD_COUNT = 256;

    TrieNode* children[CHILD_COUNT];
    bool isEndOfName;          // true if a saved name ends at this node
    std::string fullName;      // the saved name with its original capital letters

    TrieNode() : isEndOfName(false) {
        for (int i = 0; i < CHILD_COUNT; i++) children[i] = nullptr;
    }
};

class NameTrie {
public:
    // Longer lines are ignored. Game names are at most 16 characters (see
    // GameManager::cleanName); 64 bytes leaves room for non-English letters.
    static const int MAX_NAME_BYTES = 64;

    NameTrie();
    ~NameTrie();
    NameTrie(const NameTrie&) = delete;            // the Trie owns its nodes: no copying
    NameTrie& operator=(const NameTrie&) = delete;

    // insert: adds a name. Returns false if the name is empty, too long or already saved
    // (duplicates are checked without caring about capital letters). O(L), L = name length
    bool insert(const std::string& name);

    // contains: true if exactly this name (ignoring capital letters) is saved. O(L)
    bool contains(const std::string& name) const;

    // findNamesWithPrefix: up to maxResults saved names that start with prefix,
    // in alphabetical order. An empty prefix gives an empty list. O(P + K), P = prefix length,
    // K = number of nodes visited below the prefix
    std::vector<std::string> findNamesWithPrefix(const std::string& prefix, int maxResults) const;

    int size() const { return nameCount; }

    // ---- names.txt helpers ----
    // loadNamesFromFile: inserts every line of the file. A missing file is not an
    // error (first run): it simply loads nothing. Returns how many new names were added.
    int loadNamesFromFile(const std::string& filePath);

    // appendNameToFile: adds one name as a new line at the end of the file
    // (the file is created if it does not exist). Returns false if it cannot be written.
    static bool appendNameToFile(const std::string& filePath, const std::string& name);

    // trimSpaces: removes spaces, tabs and line-break characters from both ends.
    static std::string trimSpaces(const std::string& text);

private:
    TrieNode* root;
    int nameCount;

    static unsigned char toLowerByte(char character);
    const TrieNode* findNode(const std::string& text) const;   // node at the end of text, or nullptr
    void collectNames(const TrieNode* node, std::vector<std::string>& results, int maxResults) const;
    void deleteNodes(TrieNode* node);
};

#endif
