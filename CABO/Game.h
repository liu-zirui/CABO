#pragma once

#include <string>
#include <vector>
#include <algorithm>
#include <random>
#include <ctime>
#include <map>
#include <memory>
#include <utility>

#include "DebugConsole.h"

using AIMemory = std::map<int, std::map<int, int>>;

inline std::vector<std::string> AI_names = [] {
    std::vector<std::string> names = {
        "James", "Michael", "John", "Robert", "David", "William", "Richard", "Joseph",
        "Mary", "Patricia", "Jennifer", "Linda", "Elizabeth", "Barbara", "Susan", "Jessica"
    };
    std::random_device rd;
    std::mt19937 gen(rd() ^ static_cast<unsigned int>(time(nullptr)));
    std::shuffle(names.begin(), names.end(), gen);
    return names;
    }();

struct Card {
    int value;
    bool face_up = false;
};

struct Player {
    std::string username;
    std::vector<Card> hand;
    int score = 0;
    int last_turn_score = 0;
    bool has_used_score_reduction = false;
    bool is_AI = false;
    std::unique_ptr<AIMemory> memory = nullptr;
};

class Game {
public:
    Game(DebugConsole* console_ptr)
        : console_ptr(console_ptr) {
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
        AI.memory = std::make_unique<AIMemory>();
        players.push_back(std::move(AI));
    }
    void RemovePlayer(int index) {
        if (players[index].is_AI) AI_names.push_back(players[index].username.substr(std::string("AI player ").size()));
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
        auto& known_hand = (*AI.memory)[current_player];

        // Call CABO
        if (CABO_caller == -1 && known_hand.size() == AI.hand.size()) {
            int sum = 0;
            for (const auto& [index, value] : known_hand) sum += value;

            if (sum < 10) {
                CallCABO();
                return;
            }
        }

        // Evaluate best exchange
        auto best_hand_indices = AIGetBestKnownHandIndices();

        int hand_sum = -1;
        if (!best_hand_indices.empty()) {
            hand_sum = known_hand[best_hand_indices[0]]
                * static_cast<int>(best_hand_indices.size());
        }

        // Draw from discard pile
        if (hand_sum != -1 && !discard_pile.empty()) {
            int discard_value = discard_pile.back().value;

            if (discard_value < 7 && hand_sum - discard_value > 4) {
                Card card = DrawFromDiscardPile();
                Exchange(best_hand_indices, card);
                return;
            }
        }

        // Draw from deck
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

                auto it = AI.memory->find(i);

                for (int j = 0; j < static_cast<int>(players[i].hand.size()); ++j) {
                    if (it == AI.memory->end() || !it->second.contains(j)) {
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

                auto it = AI.memory->find(i);
                if (it == AI.memory->end()) continue;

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

        // Discard if skill was used
        if (use_skill) {
            Discard(card);
            return;
        }

        // Normal exchange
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

            // Update every AI's memory
            for (int i = 0; i < static_cast<int>(players.size()); ++i) {
                if (!players[i].is_AI) continue;

                auto& known_hand = (*players[i].memory)[current_player];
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

                // The acting AI knows the new card.
                // All AIs know it if it came from the discard pile.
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

            // Update every AI's memory
            for (int i = 0; i < static_cast<int>(players.size()); ++i) {
                if (!players[i].is_AI) continue;

                auto& known_hand = (*players[i].memory)[current_player];

                // All AIs can see the revealed cards
                for (int index : hand_indices) {
                    known_hand[index] = hand[index].value;
                }

                // The acting AI knows the new card.
                // All AIs know it if it came from the discard pile.
                if (i == current_player || card.face_up) {
                    known_hand[old_hand_size] = card.value;
                }
            }

            return false;
        }
    }
    int Peek(int hand_index) {
        int value = players[current_player].hand[hand_index].value;
        if (players[current_player].is_AI) (*players[current_player].memory)[current_player][hand_index] = value;
        return value;
    }
    int Spy(int player_index, int hand_index) {
        int value = players[player_index].hand[hand_index].value;
        if (players[current_player].is_AI) (*players[current_player].memory)[player_index][hand_index] = value;
        return value;
    }
    void Swap(int hand_index, int target_player_index, int target_hand_index) {
        std::swap(
            players[current_player].hand[hand_index],
            players[target_player_index].hand[target_hand_index]
        );

        for (auto& player : players) {
            if (!player.is_AI) continue;

            AIMemory& memory = *player.memory;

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



    //DEBUG
    void TestAI(int num) {
        // Add AI players
        for (int i = 0; i < num; ++i) {
            AddAIPlayer();
        }

        NewGame();

        int round_number = 1;
        int total_turns = 0;

        console_ptr->Log("");
        console_ptr->Log("################################################");
        console_ptr->Log("                    GAME START");
        console_ptr->Log("################################################");

        LogTestState("INITIAL GAME STATE");

        while (true) {
            console_ptr->Log("");
            console_ptr->Log("################################################");
            console_ptr->Log("                 ROUND #", round_number);
            console_ptr->Log("################################################");

            LogTestState("ROUND START");

            while (RoundContinues()) {
                ++total_turns;

                console_ptr->Log("");
                console_ptr->Log("================================================");
                console_ptr->Log("TURN #", total_turns);
                console_ptr->Log("================================================");

                console_ptr->Log(
                    "Acting Player: ", current_player,
                    " | ", players[current_player].username
                );

                LogTestState("BEFORE TURN");

                AITurn();

                LogTestState("AFTER TURN");

                ++current_player;

                if (current_player >= static_cast<int>(players.size())) {
                    current_player = 0;
                }
            }

            console_ptr->Log("");
            console_ptr->Log("################################################");
            console_ptr->Log("ROUND #", round_number, " ENDED");
            console_ptr->Log("################################################");

            if (CABO_caller != -1) {
                console_ptr->Log(
                    "Round ended after returning to CABO caller: ",
                    CABO_caller
                );
            }

            if (deck.empty()) {
                console_ptr->Log("Round ended because Draw Deck is empty.");
            }

            LogTestState("BEFORE ROUND SETTLEMENT");

            EndRound();

            console_ptr->Log("");
            console_ptr->Log("========== ROUND RESULTS ==========");

            for (int i = 0; i < static_cast<int>(players.size()); ++i) {
                console_ptr->Log(
                    "Player ", i,
                    " | ", players[i].username,
                    " | Round Score: ", players[i].last_turn_score,
                    " | Total Score: ", players[i].score,
                    " | Score Reduction Used: ", players[i].has_used_score_reduction
                );
            }

            LogTestState("AFTER ROUND SETTLEMENT");

            if (GameOver()) break;

            InitializeRound();

            ++round_number;

            LogTestState("NEXT ROUND INITIALIZED");
        }

        console_ptr->Log("");
        console_ptr->Log("################################################");
        console_ptr->Log("                    GAME OVER");
        console_ptr->Log("################################################");

        LogTestState("FINAL GAME STATE");

        console_ptr->Log("");
        console_ptr->Log("========== FINAL RESULTS ==========");

        for (int i = 0; i < static_cast<int>(players.size()); ++i) {
            console_ptr->Log(
                "Player ", i,
                " | ", players[i].username,
                " | Total Score: ", players[i].score
            );
        }

        console_ptr->Log("");
        console_ptr->Log("========== WINNERS ==========");

        for (int index : winners) {
            console_ptr->Log(
                "WINNER: ", players[index].username,
                " | Score: ", players[index].score
            );
        }

        console_ptr->Log("");
        console_ptr->Log("Total Rounds: ", round_number);
        console_ptr->Log("Total Turns: ", total_turns);
    }
    void LogGame() {
        console_ptr->Log("");
        console_ptr->Log("################################################");
        console_ptr->Log("                 GAME STATE");
        console_ptr->Log("################################################");

        console_ptr->Log("Current Player: ", current_player,
            " | ", players[current_player].username);

        console_ptr->Log("CABO Caller: ", CABO_caller);

        console_ptr->Log("Owner Index: ", owner_index);

        console_ptr->Log("Player Count: ", players.size());

        console_ptr->Log("Deck Size: ", deck.size());

        console_ptr->Log("Discard Pile Size: ", discard_pile.size());

        if (!deck.empty()) {
            console_ptr->Log("Next Draw: ", deck.back().value);
        }

        if (!discard_pile.empty()) {
            console_ptr->Log("Discard Top: ", discard_pile.back().value);
        }

        console_ptr->Log("");
        console_ptr->Log("================ PLAYERS =================");

        for (int i = 0; i < static_cast<int>(players.size()); ++i) {
            LogPlayer(i);
        }

        console_ptr->Log("");
        console_ptr->Log("================ DRAW DECK ================");
        console_ptr->Log("Index 0 = Bottom | Last Index = Next Draw");

        LogPile(deck);

        console_ptr->Log("");
        console_ptr->Log("================ DISCARD PILE =============");
        console_ptr->Log("Index 0 = Bottom | Last Index = Top");

        LogPile(discard_pile);

        console_ptr->Log("");
        console_ptr->Log("############## END GAME STATE ##############");
    }
    void LogPlayer(int i) {
        const Player& player = players[i];

        console_ptr->Log("");
        console_ptr->Log("---------- PLAYER ", i, " ----------");

        console_ptr->Log("Username: ", player.username);
        console_ptr->Log("Is AI: ", player.is_AI);
        console_ptr->Log("Score: ", player.score);
        console_ptr->Log("Last Turn Score: ", player.last_turn_score);
        console_ptr->Log("Used Score Reduction: ", player.has_used_score_reduction);
        console_ptr->Log("Hand Size: ", player.hand.size());

        console_ptr->Log("Hand Cards:");

        for (int j = 0; j < static_cast<int>(player.hand.size()); ++j) {
            const Card& card = player.hand[j];

            console_ptr->Log(
                "  Hand[", j, "]",
                " | Value: ", card.value,
                " | Face Up: ", card.face_up
            );
        }

        console_ptr->Log("-------- END PLAYER ", i, " --------");
    }
    void LogPlayer() {
        static int log_times = 0;
        console_ptr->Log("========== Player Log #", ++log_times, " ==========");
        for (int i = 0; i < players.size(); ++i) {
            LogPlayer(i);
        }
        console_ptr->Log("======== End Player Log #", log_times, " ========");
    }
    void LogPile(const std::vector<Card>& pile) {
        console_ptr->Log("Total Cards: ", pile.size());

        for (int i = 0; i < static_cast<int>(pile.size()); ++i) {
            const Card& card = pile[i];

            std::string position;

            if (i == 0) position = "BOTTOM";

            if (i == static_cast<int>(pile.size()) - 1) {
                if (!position.empty()) position += "/";
                position += "TOP";
            }

            console_ptr->Log(
                "  Card[", i, "]",
                " | Value: ", card.value,
                " | Face Up: ", card.face_up,
                " | Position: ", position
            );
        }
    }
    void LogAIMemory() {
        console_ptr->Log("");
        console_ptr->Log("################################################");
        console_ptr->Log("                  AI MEMORY");
        console_ptr->Log("################################################");

        for (int i = 0; i < static_cast<int>(players.size()); ++i) {
            if (!players[i].is_AI) continue;

            const AIMemory& memory = *players[i].memory;

            console_ptr->Log("");
            console_ptr->Log("========================================");
            console_ptr->Log("AI ", i, " | ", players[i].username);
            console_ptr->Log("========================================");

            for (int j = 0; j < static_cast<int>(players.size()); ++j) {
                console_ptr->Log("");
                console_ptr->Log("  Target Player ", j,
                    " | ", players[j].username);

                auto player_it = memory.find(j);

                for (int k = 0; k < static_cast<int>(players[j].hand.size()); ++k) {
                    const Card& card = players[j].hand[k];

                    bool known = false;
                    int known_value = -1;

                    if (player_it != memory.end()) {
                        auto card_it = player_it->second.find(k);

                        if (card_it != player_it->second.end()) {
                            known = true;
                            known_value = card_it->second;
                        }
                    }

                    std::string status;

                    if (!known) {
                        status = "UNKNOWN";
                    }
                    else if (known_value == card.value) {
                        status = "CORRECT";
                    }
                    else {
                        status = "WRONG";
                    }

                    console_ptr->Log(
                        "    Hand[", k, "]",
                        " | Actual: ", card.value,
                        " | Face Up: ", card.face_up,
                        " | AI Knows: ", known ? std::to_string(known_value) : "UNKNOWN",
                        " | Status: ", status
                    );
                }

                // Detect invalid remembered hand indices
                if (player_it != memory.end()) {
                    for (const auto& [index, value] : player_it->second) {
                        if (index < 0 ||
                            index >= static_cast<int>(players[j].hand.size())) {

                            console_ptr->Log(
                                "    STALE MEMORY!",
                                " | Hand Index: ", index,
                                " | Remembered Value: ", value
                            );
                        }
                    }
                }
            }

            // Detect invalid player indices
            for (const auto& [player_index, known_hand] : memory) {
                if (player_index < 0 ||
                    player_index >= static_cast<int>(players.size())) {

                    console_ptr->Log(
                        "INVALID PLAYER MEMORY!",
                        " | Player Index: ", player_index
                    );
                }
            }
        }

        console_ptr->Log("");
        console_ptr->Log("############## END AI MEMORY ##############");
    }
    void LogCardInventory() {
        std::vector<int> total_counts(14, 0);
        std::vector<int> deck_counts(14, 0);
        std::vector<int> discard_counts(14, 0);

        std::vector<std::vector<int>> hand_counts(
            players.size(), std::vector<int>(14, 0)
        );

        int total_cards = 0;

        auto count_pile = [&](const std::vector<Card>& pile, std::vector<int>& counts) {
            for (const auto& card : pile) {
                ++counts[card.value];
                ++total_counts[card.value];
                ++total_cards;
            }
            };

        count_pile(deck, deck_counts);
        count_pile(discard_pile, discard_counts);

        for (int i = 0; i < static_cast<int>(players.size()); ++i) {
            count_pile(players[i].hand, hand_counts[i]);
        }

        console_ptr->Log("");
        console_ptr->Log("################################################");
        console_ptr->Log("                CARD INVENTORY");
        console_ptr->Log("################################################");

        for (int value = 0; value <= 13; ++value) {
            int expected = (value == 0 || value == 13) ? 2 : 4;

            console_ptr->Log("");
            console_ptr->Log(
                "Value ", value,
                " | Total: ", total_counts[value],
                " | Expected: ", expected,
                " | Deck: ", deck_counts[value],
                " | Discard: ", discard_counts[value]
            );

            for (int i = 0; i < static_cast<int>(players.size()); ++i) {
                console_ptr->Log(
                    "  Player ", i,
                    " | ", players[i].username,
                    " | Count: ", hand_counts[i][value]
                );
            }
        }

        console_ptr->Log("");
        console_ptr->Log("TOTAL CARDS: ", total_cards);
        console_ptr->Log("EXPECTED CARDS: 52");

        console_ptr->Log("############ END CARD INVENTORY ############");
    }
    void LogTestState(const std::string& title) {
        console_ptr->Log("");
        console_ptr->Log("");
        console_ptr->Log("################################################");
        console_ptr->Log("STATE SNAPSHOT: ", title);
        console_ptr->Log("################################################");

        LogGame();

        LogAIMemory();

        LogCardInventory();

        console_ptr->Log("");
        console_ptr->Log("############ END STATE SNAPSHOT ############");
    }
private:
    DebugConsole* const console_ptr;
    int owner_index = -1;
    std::vector<Player> players;
    std::vector<int> winners;
    std::vector<Card> deck;
    std::vector<Card> discard_pile;
    int current_player;
    int CABO_caller;
    inline void ShuffleDeck(unsigned int seed = 0) {
        if (seed == 0) {
            std::random_device rd;
            seed = rd() ^ static_cast<unsigned int>(time(nullptr));
        }
        std::mt19937 gen(seed);
        std::shuffle(deck.begin(), deck.end(), gen);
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
        auto& known_hand = (*AI.memory)[current_player];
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
            if (!players[i].is_AI) continue;

            AIMemory& memory = *players[i].memory;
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
        ShuffleDeck(1);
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
        } else {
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
                } else {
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
