#include "Game.h"

void Game::TestAI(int num) {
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
void Game::LogGame() {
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
void Game::LogPlayer(int i) {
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
void Game::LogPlayer() {
    static int log_times = 0;
    console_ptr->Log("========== Player Log #", ++log_times, " ==========");
    for (int i = 0; i < players.size(); ++i) {
        LogPlayer(i);
    }
    console_ptr->Log("======== End Player Log #", log_times, " ========");
}
void Game::LogPile(const std::vector<Card>& pile) {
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
void Game::LogAIMemory() {
    console_ptr->Log("");
    console_ptr->Log("################################################");
    console_ptr->Log("                  AI MEMORY");
    console_ptr->Log("################################################");
    for (int i = 0; i < static_cast<int>(players.size()); ++i) {
        const auto& memory = players[i].memory.card_values;
        console_ptr->Log("");
        console_ptr->Log("========================================");
        console_ptr->Log("Player ", i, " | ", players[i].username);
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
                    " | Knows: ", known ? std::to_string(known_value) : "UNKNOWN",
                    " | Status: ", status
                );
            }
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
void Game::LogCardInventory() {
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
void Game::LogTestState(const std::string& title) {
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
