#pragma once

#include <string>
#include <vector>
#include <algorithm>
#include <random>
#include <ctime>
#include <map>

#include "DebugConsole.h"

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
};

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

std::map<int, std::vector<int>> AI_memory;

class Game {
public:
    Game(DebugConsole* console_ptr)
        : console_ptr(console_ptr) {
    }
    void AddPlayer(Player player) {
        players.push_back(player);
        LogPlayer();
    }
    void AddAIPlayer() {
		int index = static_cast<int>(players.size());
        Player AI;
        AI.username = "AI player " + AI_names.back();
        AI_names.pop_back();
		AI.is_AI = true;
        players.push_back(AI);
        AI_memory[index] = std::vector<int>(49, -1);
        LogPlayer();
    }
    void RemovePlayer(int index) {
        std::vector<Player> new_players;
        for(int i = 0; i < index; ++i) {
			new_players.push_back(players[i]);
		}
        if (players[index].is_AI) {
            AI_names.push_back(players[index].username.substr(std::string("AI player ").size()));
            AI_memory.erase(index);
		}
        for (int i = index + 1; i < static_cast<int>(players.size()); ++i) {
            if (players[i].is_AI) {
                AI_memory[i - 1] = AI_memory[i];
                AI_memory.erase(i);
            }
            new_players.push_back(players[i]);
        }
        players = new_players;
        LogPlayer();
    }
    void Start() {
        winners.clear();
        for (auto& player : players) {
            player.score = 0;
            player.last_turn_score = 0;
            player.has_used_score_reduction = false;
        }
        while (!GameOver()) {
			Round();
            LogGame();
        }
		//TODO: print winners
    }
    void Round() {
        InitializeRound();
        while (current_player != CABO_caller && draw_pile.size()) {
			Turn(current_player);
            ++current_player;
            if (current_player >= static_cast<int>(players.size())) current_player = 0;
        }
        EndRound();
        Sleep(10000); // Temporary sleep to simulate the end of the round
    }
    void Turn(int player_index) {
        if (players[player_index].is_AI) {
            AITurn(player_index);
        }
        else {
            // TODO: Human turn logic
        }
    }

    void AITurn(int player_index) {
        // TODO: AI turn logic
    }
    void ReplaceCard(Card card) {

    }
    void ViewCard(int target_player_index, int target_hand_index) {

    }

    void SwapCards(
        int player1_index, int hand1_index,
        int player2_index, int hand2_index
    );
    Card DrawFromDrawPile() {
        Card card = draw_pile.back();
        draw_pile.pop_back();
        return card;
	}
    Card DrawFromDiscardPile() {
        Card card = discard_pile.back();
        discard_pile.pop_back();
        return card;
    }
    void CallCABO(int player_index) {

    }
    void DiscardCard(Card card) {
        card.face_up = true;
        discard_pile.push_back(card);
    }


    //DEBUG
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
        console_ptr->Log("Draw Pile (", draw_pile.size(), " cards):");
        LogPile(draw_pile);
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
private:
    DebugConsole* const console_ptr;
    std::vector<Player> players;
    std::vector<Card> draw_pile;
    std::vector<Card> discard_pile;
    int current_player;
    int CABO_caller;
	std::vector<int> winners;
    void InitializeRound() {
        current_player = 0;
        CABO_caller = -1;
        for (auto& player : players) player.hand.clear();
        draw_pile.clear();
        discard_pile.clear();
        for (int value = 0; value <= 13; ++value) {
            int count = (value == 0 || value == 13) ? 2 : 4;
            for (int i = 0; i < count; ++i) {
                draw_pile.push_back({ value, false });
            }
        }
        std::random_device rd;
        std::mt19937 gen(rd() ^ static_cast<unsigned int>(time(nullptr)));
        std::shuffle(draw_pile.begin(), draw_pile.end(), gen);
        DiscardCard(DrawFromDrawPile());
        for (auto& player : players) {
            for (int i = 0; i < 4; ++i) {
                player.hand.push_back(DrawFromDrawPile());
            }
        }
    }
    int Bomb() const {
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