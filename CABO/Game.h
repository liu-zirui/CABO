#pragma once

#include <string>
#include <vector>
#include <algorithm>
#include <random>
#include <ctime>
#include <map>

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

        LogPlayer();
    }
    void AddAIPlayer() {
        Player AI;
        AI.username = "AI player " + AI_names.back();
        AI_names.pop_back();
        AI.is_AI = true;
        AI.memory = std::make_unique<AIMemory>();
        players.push_back(std::move(AI));

        LogPlayer();
    }
    void RemovePlayer(int index) {
        if (players[index].is_AI) AI_names.push_back(players[index].username.substr(std::string("AI player ").size()));players.erase(players.begin() + index);

        LogPlayer();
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
    void NextTrun() {
        while (RoundContinues()) {
            if (players[current_player].is_AI) {
                AITurn();
            }
            else {
                break;
            }
			NextPlayer();
		}
    }
    void AITurn() {
        // TODO: AI turn logic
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
    bool Exchange(int player_index, const std::vector<int>& hand_indices, Card card) {
        auto& hand = players[player_index].hand;
        hand.push_back(card);
        bool all_same = true;
        for (int index : hand_indices) {
            if (hand[index].value != hand[hand_indices[0]].value) {
                all_same = false;
                break;
            }
        }
        if (all_same) {
            for (int index : hand_indices) {
                Discard(hand[index]);
            }
            for (auto it = hand_indices.rbegin(); it != hand_indices.rend(); ++it) {
                hand.erase(hand.begin() + *it);
            }
			return true;
        }
        else {
            for (int index : hand_indices) {
                hand[index].face_up = true;
            }
			return false;
        }
    }
    int Peek(int hand_index) {
        return players[current_player].hand[hand_index].value;
    }
    int Spy(int player_index, int hand_index) {
        return players[player_index].hand[hand_index].value;
    }
    void Swap(int hand_index, int target_player_index, int target_hand_index) {
        std::swap(players[current_player].hand[hand_index], players[target_player_index].hand[target_hand_index]);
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
private:
    DebugConsole* const console_ptr;
    std::vector<Player> players;
    std::vector<int> winners;
    std::vector<Card> deck;
    std::vector<Card> discard_pile;
    int current_player;
    int CABO_caller;
    inline void NextPlayer() {
        ++current_player;
        if (current_player >= static_cast<int>(players.size())) current_player = 0;
    }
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
        ShuffleDeck(0);
        Discard(DrawFromDeck());
        for (auto& player : players) {
            for (int i = 0; i < 4; ++i) {
                player.hand.push_back(DrawFromDeck());
            }
        }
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


    //DEBUG
    void LogTurn() {
        console_ptr->Log("========== Game ==========");
        console_ptr->Log("Current Player: ", current_player,
            " | CABO Caller: ", CABO_caller,
            " | Deck: ", deck.size(),
            " | Discard: ", discard_pile.back().value);

        for (int i = 0; i < players.size(); ++i) {
            const auto& player = players[i];
            std::string hand;
            for (const auto& card : player.hand) {
                hand += std::to_string(card.value);
                hand += card.face_up ? "*" : " ";
            }
            console_ptr->Log(i, " | ", player.username,
                " | Score: ", player.score,
                " | Hand: ", hand);
        }
    }
    void LogPlayer() {
        static int log_times = 0;
        console_ptr->Log("========== Player Log #", ++log_times, " ==========");
        for (int i = 0; i < players.size(); ++i) {
            LogPlayer(i);
        }
        console_ptr->Log("======== End Player Log #", log_times, " ========");
    }
    void LogGame() {
        static int log_times = 0;
        console_ptr->Log("========== Game Log #", ++log_times, " ==========");
        LogPlayer();
        console_ptr->Log("Draw Pile (", deck.size(), " cards):");
        LogPile(deck);
        console_ptr->Log("Discard Pile (", discard_pile.size(), " cards):");
        LogPile(discard_pile);
        console_ptr->Log("======== End Game Log #", log_times, " ========");
    }
    void LogPile(const std::vector<Card>& pile) {
        for (int i = 0; i < pile.size(); ++i) {
            const Card& card = pile[i];
            console_ptr->Log(
                "  Card ", i,
                " | Value: ", card.value,
                " | FaceUp: ", card.face_up ? "true" : "false"
            );
        }
    }
    void LogPlayer(int i) {
        const Player& player = players[i];
        console_ptr->Log("Player ", i);
        console_ptr->Log("Username: ", player.username);
        console_ptr->Log("Score: ", player.score);
        console_ptr->Log("Hand:");
        LogPile(player.hand);
    }
};
