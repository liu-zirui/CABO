#pragma once
#include <string>
#include <vector>
#include <algorithm>
#include <random>
#include <ctime>
#include <map>
#include <utility>
#include "DebugConsole.h"

struct Card {
    int value;
    bool face_up = false;
};

struct AIMemory {
    std::map<int, std::map<int, int>> card_values;
};

struct Player {
    std::string username;
    std::vector<Card> hand;
    int score = 0;
    int last_turn_score = 0;
    bool has_used_score_reduction = false;
    bool is_AI = false;
    AIMemory memory;
};

class Game {
public:
    Game(DebugConsole* console_ptr, unsigned int seed = 0)
        : console_ptr(console_ptr) {
        if (seed == 0) {
            std::random_device rd;
            seed = rd() ^ static_cast<unsigned int>(time(nullptr));
        }
        gen.seed(seed);
        std::shuffle(AI_names.begin(), AI_names.end(), gen);
    }
    void AddPlayer(const std::string& username) {
        Player player;
        player.username = username;
        players.push_back(std::move(player));
    }
    void AddAIPlayer() {
        Player AI;
        AI.username = "AI player " + AI_names.back();
        AI_names.pop_back();
        AI.is_AI = true;
        players.push_back(std::move(AI));
    }
    void RemovePlayer(int index) {
        if (players[index].username.starts_with("AI player ")) {
            AI_names.push_back(players[index].username.substr(std::string("AI player ").size()));
        }
        players.erase(players.begin() + index);
    }
    void NewGame() {
        winners.clear();
        for (auto& player : players) {
            player.score = 0;
            player.last_turn_score = 0;
            player.has_used_score_reduction = false;
        }
        InitializeRound();
    }
    void NewTurn() {
        ++current_player;
        if (current_player >= static_cast<int>(players.size())) current_player = 0;
        if (players[current_player].is_AI) {
            AITurn();
            NewTurn();
        }
    }

    void AITurn() {
        Player& AI = players[current_player];
        auto& known_hand = AI.memory.card_values[current_player];
        if (CABO_caller == -1 && known_hand.size() == AI.hand.size()) {
            int sum = 0;
            for (const auto& [index, value] : known_hand) sum += value;
            if (sum < 10) {
                CallCABO();
                return;
            }
        }
        auto best_hand_indices = AIGetBestKnownHandIndices();
        int hand_sum = -1;
        if (!best_hand_indices.empty()) {
            hand_sum = known_hand[best_hand_indices[0]] * static_cast<int>(best_hand_indices.size());
        }
        if (hand_sum != -1 && !discard_pile.empty()) {
            int discard_value = discard_pile.back().value;

            if (discard_value < 7 && hand_sum - discard_value > 4) {
                Card card = DrawFromDiscardPile();
                Exchange(best_hand_indices, card);
                return;
            }
        }
        Card card = DrawFromDeck();
        bool use_skill = false;
        switch (card.value) {
        case 7:
        case 8:
            for (int i = 0; i < static_cast<int>(AI.hand.size()); ++i) {
                if (!known_hand.contains(i)) {
                    Peek(i);
                    use_skill = true;
                    break;
                }
            }
            break;
        case 9:
        case 10:
            for (int offset = 1; offset < static_cast<int>(players.size()); ++offset) {
                int i = (current_player + offset) % static_cast<int>(players.size());
                auto it = AI.memory.card_values.find(i);
                for (int j = 0; j < static_cast<int>(players[i].hand.size()); ++j) {
                    if (it == AI.memory.card_values.end() || !it->second.contains(j)) {
                        Spy(i, j);
                        use_skill = true;
                        break;
                    }
                }
                if (use_skill) break;
            }
            break;
        case 11:
        case 12: {
            int own_index = -1;
            int own_max = -1;
            for (const auto& [index, value] : known_hand) {
                if (value > own_max) {
                    own_max = value;
                    own_index = index;
                }
            }
            int target_player = -1;
            int target_index = -1;
            int target_min = 14;
            for (int offset = 1; offset < static_cast<int>(players.size()); ++offset) {
                int i = (current_player + offset) % static_cast<int>(players.size());
                auto it = AI.memory.card_values.find(i);
                if (it == AI.memory.card_values.end()) continue;
                for (const auto& [index, value] : it->second) {
                    if (value < target_min) {
                        target_min = value;
                        target_player = i;
                        target_index = index;
                    }
                }
            }
            if (own_index != -1 && target_index != -1 && own_max > target_min) {
                Swap(own_index, target_player, target_index);
                use_skill = true;
            }
            break;
        }
        }
        if (use_skill) {
            Discard(card);
            return;
        }
        if (hand_sum > card.value) {
            Exchange(best_hand_indices, card);
        }
        else {
            Discard(card);
        }
    }

    void CallCABO() {
        CABO_caller = current_player;
    }
    Card DrawFromDeck() {
        Card card = deck.back();
        deck.pop_back();
        return card;
    }
    Card DrawFromDiscardPile() {
        Card card = discard_pile.back();
        discard_pile.pop_back();
        return card;
    }
    void Discard(Card card) {
        card.face_up = true;
        discard_pile.push_back(card);
    }
    bool Exchange(const std::vector<int>& hand_indices, Card card) {
        auto& hand = players[current_player].hand;
        int old_hand_size = static_cast<int>(hand.size());

        hand.push_back(card);

        bool all_same = !hand_indices.empty();

        for (int index : hand_indices) {
            if (hand[index].value != hand[hand_indices[0]].value) {
                all_same = false;
                break;
            }
        }

        // Exchange succeeded: discard selected cards
        if (all_same) {
            for (int index : hand_indices) {
                Discard(hand[index]);
            }

            // Sort indices for correct erasure
            std::vector<int> sorted_indices = hand_indices;
            std::sort(sorted_indices.begin(), sorted_indices.end());

            for (auto it = sorted_indices.rbegin(); it != sorted_indices.rend(); ++it) {
                hand.erase(hand.begin() + *it);
            }

            // New card's final index
            int new_card_index = old_hand_size - static_cast<int>(sorted_indices.size());

            // Update every player's memory
            for (int i = 0; i < static_cast<int>(players.size()); ++i) {

                auto& known_hand = players[i].memory.card_values[current_player];
                std::map<int, int> updated_hand;

                // Move remaining knowledge to new indices
                for (const auto& [index, value] : known_hand) {
                    if (std::binary_search(
                        sorted_indices.begin(), sorted_indices.end(), index)) {
                        continue;
                    }

                    int removed_before = static_cast<int>(
                        std::lower_bound(sorted_indices.begin(), sorted_indices.end(), index)
                        - sorted_indices.begin()
                        );

                    updated_hand[index - removed_before] = value;
                }

                // The acting player knows the new card.
                // All players know it if it came from the discard pile.
                if (i == current_player || card.face_up) {
                    updated_hand[new_card_index] = card.value;
                }

                known_hand = std::move(updated_hand);
            }

            return true;
        }

        // Exchange failed: reveal selected cards
        else {
            for (int index : hand_indices) {
                hand[index].face_up = true;
            }

            // Update every player's memory
            for (int i = 0; i < static_cast<int>(players.size()); ++i) {

                auto& known_hand = players[i].memory.card_values[current_player];

                // All players can see the revealed cards
                for (int index : hand_indices) {
                    known_hand[index] = hand[index].value;
                }

                // The acting player knows the new card.
                // All players know it if it came from the discard pile.
                if (i == current_player || card.face_up) {
                    known_hand[old_hand_size] = card.value;
                }
            }

            return false;
        }
    }
    int Peek(int hand_index) {
        int value = players[current_player].hand[hand_index].value;
        players[current_player].memory.card_values[current_player][hand_index] = value;
        return value;
    }
    int Spy(int player_index, int hand_index) {
        int value = players[player_index].hand[hand_index].value;
        players[current_player].memory.card_values[player_index][hand_index] = value;
        return value;
    }
    void Swap(int hand_index, int target_player_index, int target_hand_index) {
        std::swap(
            players[current_player].hand[hand_index],
            players[target_player_index].hand[target_hand_index]
        );

        for (auto& player : players) {

            auto& memory = player.memory.card_values;

            auto& own_memory = memory[current_player];
            auto& target_memory = memory[target_player_index];

            auto own_it = own_memory.find(hand_index);
            auto target_it = target_memory.find(target_hand_index);

            bool own_known = own_it != own_memory.end();
            bool target_known = target_it != target_memory.end();

            int own_value = own_known ? own_it->second : -1;
            int target_value = target_known ? target_it->second : -1;

            // Remove old knowledge
            own_memory.erase(hand_index);
            target_memory.erase(target_hand_index);

            // Move knowledge with the cards
            if (target_known) {
                own_memory[hand_index] = target_value;
            }

            if (own_known) {
                target_memory[target_hand_index] = own_value;
            }

            // Update publicly visible cards
            const Card& own_card = players[current_player].hand[hand_index];
            const Card& target_card = players[target_player_index].hand[target_hand_index];

            if (own_card.face_up) {
                own_memory[hand_index] = own_card.value;
            }

            if (target_card.face_up) {
                target_memory[target_hand_index] = target_card.value;
            }
        }
    }

    int GetOwnerIndex() const {
        return owner_index;
    }
    const std::vector<Player>& GetPlayers() const {
        return players;
    }
    const std::vector<Card>& GetDeck() const {
        return deck;
    }
    const std::vector<Card>& GetDiscardPile() const {
        return discard_pile;
    }
    int GetCurrentPlayer() const {
        return current_player;
    }
    int GetCABOCaller() const {
        return CABO_caller;
    }
    const std::vector<int>& GetWinners() const {
        return winners;
    }

    // DEBUG
    void TestAI(int num);
    void LogGame();
    void LogPlayer(int i);
    void LogPlayer();
    void LogPile(const std::vector<Card>& pile);
    void LogAIMemory();
    void LogCardInventory();
    void LogTestState(const std::string& title);
private:
    DebugConsole* const console_ptr;
    std::mt19937 gen;
    std::vector<std::string> AI_names = {
    "James", "Michael", "John", "Robert", "David", "William", "Richard", "Joseph",
    "Mary", "Patricia", "Jennifer", "Linda", "Elizabeth", "Barbara", "Susan", "Jessica"
    };
    int owner_index = -1;
    std::vector<Player> players;
    std::vector<int> winners;
    std::vector<Card> deck;
    std::vector<Card> discard_pile;
    int current_player;
    int CABO_caller;
    void AITakeover(int player_index) {
        players[player_index].is_AI = true;
    }
    void PlayerTakeover(int player_index) {
        players[player_index].is_AI = false;
    }
    inline bool RoundContinues() const {
        return current_player != CABO_caller && !deck.empty();
    }
    inline int Bomb() const {
        for (int i = 0; i < players.size(); ++i) {
            int count12 = 0;
            int count13 = 0;
            for (const auto& card : players[i].hand) {
                if (card.value == 12) ++count12;
                if (card.value == 13) ++count13;
            }
            if (players[i].hand.size() == 4 && count12 == 2 && count13 == 2) return i;
        }
        return -1;
    }
    std::vector<int> AIGetBestKnownHandIndices() {
        if (!players[current_player].is_AI) return {};
        Player& AI = players[current_player];
        auto& known_hand = AI.memory.card_values[current_player];
        if (known_hand.empty()) return {};
        std::map<int, std::vector<int>> groups;
        for (const auto& [index, value] : known_hand) groups[value].push_back(index);
        std::vector<int> hand_indices;
        int max_sum = -1;
        for (const auto& [value, indices] : groups) {
            int sum = value * static_cast<int>(indices.size());
            if (sum > max_sum) {
                max_sum = sum;
                hand_indices = indices;
            }
        }
        return hand_indices;
    }
    void InitializeAIMemory() {
        for (int i = 0; i < static_cast<int>(players.size()); ++i) {

            auto& memory = players[i].memory.card_values;
            memory.clear();

            memory[i][0] = players[i].hand[0].value;
            memory[i][1] = players[i].hand[1].value;
        }
    }
    void InitializeRound() {
        current_player = 0;
        for (int i = 1; i < static_cast<int>(players.size()); ++i) {
            if (players[i].score > players[current_player].score) {
                current_player = i;
            }
        }
        CABO_caller = -1;
        for (auto& player : players) player.hand.clear();
        deck.clear();
        discard_pile.clear();
        for (int value = 0; value <= 13; ++value) {
            int count = (value == 0 || value == 13) ? 2 : 4;
            for (int i = 0; i < count; ++i) {
                deck.push_back({ value, false });
            }
        }
        std::shuffle(deck.begin(), deck.end(), gen);
        Discard(DrawFromDeck());
        for (auto& player : players) {
            for (int i = 0; i < 4; ++i) {
                player.hand.push_back(DrawFromDeck());
            }
        }
        InitializeAIMemory();
    }
    void EndRound() {
        int bomb_player_index = Bomb();
        if (bomb_player_index != -1) {
            players[bomb_player_index].last_turn_score = 0;
            for (int i = 0; i < players.size(); ++i) {
                if (i != bomb_player_index) {
                    players[i].last_turn_score = 50;
                }
            }
        }
        else {
            for (auto& player : players) {
                player.last_turn_score = 0;
            }
            for (auto& player : players) {
                for (const auto& card : player.hand) {
                    player.last_turn_score += card.value;
                }
            }
            if (CABO_caller != -1) {
                int min_turn_score = players[CABO_caller].last_turn_score;
                for (int i = 0; i < players.size(); ++i) {
                    if (players[i].last_turn_score < min_turn_score) {
                        min_turn_score = players[i].last_turn_score;
                    }
                }
                if (players[CABO_caller].last_turn_score == min_turn_score) {
                    players[CABO_caller].last_turn_score = 0;
                }
                else {
                    players[CABO_caller].last_turn_score += 10;
                }
            }
        }
        for (auto& player : players) {
            player.score += player.last_turn_score;
            if (!player.has_used_score_reduction && player.score == 100) {
                player.score = 50;
                player.has_used_score_reduction = true;
            }
        }
    }
    bool GameOver() {
        bool game_over = false;
        for (const auto& player : players) {
            if (player.score > 100) game_over = true;
        }
        if (!game_over) return false;
        int min_score = players[0].score;
        int min_turn_score = players[0].last_turn_score;
        for (const auto& player : players) {
            if (player.score < min_score || (player.score == min_score && player.last_turn_score < min_turn_score)) {
                min_score = player.score;
                min_turn_score = player.last_turn_score;
            }
        }
        for (int i = 0; i < players.size(); ++i) {
            if (players[i].score == min_score &&
                players[i].last_turn_score == min_turn_score) {
                winners.push_back(i);
            }
        }
        return true;
    }
};
