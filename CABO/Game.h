#pragma once

#include <vector>
#include <algorithm>
#include <random>

class DebugConsole;

struct Card {
    int value;
    bool faceUp = false;
};

struct Player {
    std::string username;
    std::vector<Card> hand;
	int score = 0;
};

class Game {
public:
    explicit Game(DebugConsole* console_ptr, const std::string& hostUsername)
        : console_ptr(console_ptr), players{ {hostUsername, {}} } {
		Player a = { "lzr", {} };
        a.score = 100;
		players.push_back(a);
        LogPlayers();
    }
private:
    DebugConsole* const console_ptr;
    std::vector<Player> players;
    std::vector<Card> draw_pile;
    std::vector<Card> discard_pile;

    void InitializeRound() {
        draw_pile.clear();

        for (int value = 0; value <= 12; ++value) {
            for (int i = 0; i < 4; ++i) {
                draw_pile.push_back({ value, false });
            }
        }

        std::random_device rd;
        std::mt19937 gen(rd());

        std::shuffle(draw_pile.begin(), draw_pile.end(), gen);
	}

    void LogPlayers() {
        for (size_t i = 0; i < players.size(); ++i) {
            const Player& player = players[i];
            console_ptr->Log("Player ", i);
            console_ptr->Log("Username: ", player.username);
            console_ptr->Log("Score: ", player.score);
            console_ptr->Log("Hand:");
            for (size_t j = 0; j < player.hand.size(); ++j) {
                const Card& card = player.hand[j];
                console_ptr->Log(
                    "  Card ", j,
                    " | Value: ", card.value,
                    " | FaceUp: ", card.faceUp ? "true" : "false"
                );
            }
        }
    }
};