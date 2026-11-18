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
    explicit Game(DebugConsole* console_ptr, const std::string& host_username)
        : console_ptr(console_ptr), players{ {host_username, {}} } {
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
        for (auto& player : players) player.score = 0;
        while (!game_over) {
            LogGame();
            InitializeRound();

			Sleep(10000); // Simulate round duration
        }
    }
    void CallCABO(int index) {

    }
    Card DrawCard(std::vector<Card>& pile) {
        Card card = pile.back();
        pile.pop_back();
        return card;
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
    bool game_over = false;
    void InitializeRound() {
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
        DiscardCard(DrawCard(draw_pile));
        for (auto& player : players) {
            for (int i = 0; i < 4; ++i) {
                player.hand.push_back(DrawCard(draw_pile));
            }
        }
    }
};