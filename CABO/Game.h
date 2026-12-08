#pragma once

#include <string>
#include <vector>
#include <algorithm>
#include <random>
#include <map>
#include <utility>
#include "DebugConsole.h"

struct Card {
    int value = 0;
    bool face_up = false;
};

struct AIMemory {
    std::map<int, std::map<int, int>> card_values;
};

enum class Phase { Lobby, Playing, Results, RoundResults, RoundPreparation };
enum class ActionType { None, DrawDeck, DrawDiscard, Exchange, Discard, Peek, Spy, Swap, CallCABO, Continue, NextRound, Ready };
enum class EventType { None, DrawDeck, DrawDiscard, Exchange, ExchangeFailed, Discard, Peek, Spy, Swap, CallCABO, Takeover };

struct Action {
    ActionType type = ActionType::None;
    std::vector<int> indices;
    int own = -1;
    int target = -1;
    int other = -1;
};

struct GameEvent {
    EventType type = EventType::None;
    int count = 0;
    int target = -1;
    int own = -1;
    int other = -1;
    std::vector<int> indices;
    std::string target_name;
};

struct RevealedCard {
    int player = -1;
    int index = -1;
    int value = -1;
};

struct Player {
    std::string username;
    std::vector<Card> hand;
    int score = 0;
    int last_turn_score = 0;
    bool has_used_score_reduction = false;
    bool is_AI = false;
    bool ready_next_round = false;
    AIMemory memory;
    std::vector<RevealedCard> reveal_buffer;
    GameEvent last_action;
};

struct PlayerView {
    std::string username;
    int score = 0;
    int last_turn_score = 0;
    bool is_AI = false;
    std::vector<int> hand;
    GameEvent last_action;
};

struct GameView {
    Phase phase = Phase::Lobby;
    int revision = 0;
    int viewer = -1;
    int owner = -1;
    int current = -1;
    int cabo = -1;
    int round = 0;
    int deck_count = 0;
    int discard_count = 0;
    int discard_top = -1;
    bool draw_pending = false;
    bool from_deck = false;
    bool reveal_pending = false;
    int drawn_value = -1;
    bool viewer_ready = false;
    std::vector<PlayerView> players;
    std::vector<RevealedCard> reveal_buffer;
    std::vector<int> winners;
};

class Game {
public:
    Game(DebugConsole* console_ptr, unsigned int seed = 0)
        : console_ptr(console_ptr), gen(seed ? seed : std::random_device{}()) {
        std::shuffle(AI_names.begin(), AI_names.end(), gen);
    }

    int AddPlayer(const std::string& username, bool AI = false) {
        if (phase != Phase::Lobby || players.size() >= 4) return -1;
        Player player;
        player.username = UniqueName(username);
        player.is_AI = AI;
        players.push_back(std::move(player));
        if (owner_index == -1 && !AI) owner_index = GetPlayerCount() - 1;
        ++revision;
        return static_cast<int>(players.size()) - 1;
    }

    int AddAIPlayer() {
        if (phase != Phase::Lobby || players.size() >= 4) return -1;
        std::string name = "AI player " + AI_names.back();
        std::rotate(AI_names.rbegin(), AI_names.rbegin() + 1, AI_names.rend());
        return AddPlayer(name, true);
    }

    void SetPlayerDisconnected(int index) {
        if (phase == Phase::Results || index < 0 || index >= GetPlayerCount() || players[index].is_AI) return;
        Player& player = players[index];
        player.is_AI = true;
        player.username = UniqueName("AI player " + player.username);
        player.reveal_buffer.clear();
        if (phase == Phase::RoundResults || phase == Phase::RoundPreparation) player.ready_next_round = true;
        AdvanceRoundIfReady();
        ++revision;
    }

    void RemoveLobbyPlayer(int index) {
        if (phase != Phase::Lobby || index < 0 || index >= GetPlayerCount()) return;
        players.erase(players.begin() + index);
        if (owner_index == index) {
            owner_index = -1;
            for (int i = 0; i < GetPlayerCount(); ++i) {
                if (!players[i].is_AI) {
                    owner_index = i;
                    break;
                }
            }
        }
        else if (owner_index > index) --owner_index;
        ++revision;
    }

    void ResetRoom() {
        players.clear();
        winners.clear();
        deck.clear();
        discard_pile.clear();
        phase = Phase::Lobby;
        owner_index = current_player = CABO_caller = -1;
        round_number = turn_number = 0;
        draw_pending = from_deck = reveal_pending = false;
        drawn_card = {};
        ++revision;
    }

    bool NewGame() {
        if (phase != Phase::Lobby || players.size() < 2) return false;
        InitializeRound();
        ++revision;
        return true;
    }

    bool ProcessAction(int index, const Action& action) {
        if (index < 0 || index >= GetPlayerCount()) return false;
        Player& player = players[index];
        if (phase == Phase::RoundPreparation) {
            if (action.type != ActionType::Ready || action.own != round_number || action.target != -1 || action.other != -1 || !action.indices.empty() || player.is_AI || player.ready_next_round) return false;
            player.ready_next_round = true;
            player.reveal_buffer.clear();
            AdvanceRoundIfReady();
            ++revision;
            return true;
        }
        if (phase == Phase::RoundResults) {
            if (action.type != ActionType::NextRound || action.own != round_number || action.target != -1 || action.other != -1 || !action.indices.empty() || player.is_AI || player.ready_next_round) return false;
            player.ready_next_round = true;
            AdvanceRoundIfReady();
            ++revision;
            return true;
        }
        if (phase != Phase::Playing || index != current_player) return false;
        auto valid = [&](int p, int i) {
            return p >= 0 && p < GetPlayerCount() && i >= 0 && i < static_cast<int>(players[p].hand.size());
            };
        if (reveal_pending) {
            if (action.type != ActionType::Continue) return false;
            FinishTurn();
        }
        else if (!draw_pending) {
            switch (action.type) {
            case ActionType::DrawDeck:
            case ActionType::DrawDiscard:
            {
                bool draw_deck = action.type == ActionType::DrawDeck;
                auto& pile = draw_deck ? deck : discard_pile;
                if (pile.empty()) return false;
                from_deck = draw_deck;
                player.reveal_buffer.clear();
                drawn_card = pile.back();
                pile.pop_back();
                draw_pending = true;
                if (from_deck) player.reveal_buffer.push_back({ index, -1, drawn_card.value });
                player.last_action = { from_deck ? EventType::DrawDeck : EventType::DrawDiscard };
                break;
            }
            case ActionType::CallCABO:
            {
                if (CABO_caller != -1) return false;
                CABO_caller = index;
                player.last_action = { EventType::CallCABO };
                FinishTurn();
                break;
            }
            default:
            {
                return false;
            }
            }
        }
        else {
            switch (action.type) {
            case ActionType::Exchange:
            {
                auto indices = action.indices;
                std::sort(indices.begin(), indices.end());
                if (indices.empty() || !valid(index, indices.front()) || !valid(index, indices.back())) return false;
                if (std::adjacent_find(indices.begin(), indices.end()) != indices.end()) return false;
                bool success = Exchange(indices);
                player.last_action = { success ? EventType::Exchange : EventType::ExchangeFailed, static_cast<int>(indices.size()) };
                player.last_action.indices = indices;
                FinishTurn();
                break;
            }
            case ActionType::Discard:
            {
                Discard(drawn_card);
                player.last_action = { EventType::Discard };
                FinishTurn();
                break;
            }
            case ActionType::Peek:
            case ActionType::Spy:
            {
                bool peek = action.type == ActionType::Peek;
                if (!from_deck || (peek ? drawn_card.value < 7 || drawn_card.value > 8 : drawn_card.value < 9 || drawn_card.value > 10)) return false;
                int p = peek ? index : action.target;
                int i = peek ? action.own : action.other;
                if (!valid(p, i) || (!peek && p == index)) return false;
                int value = players[p].hand[i].value;
                player.memory.card_values[p][i] = value;
                player.reveal_buffer = { { p, i, value } };
                player.last_action = { peek ? EventType::Peek : EventType::Spy, 1, p };
                player.last_action.own = peek ? i : -1;
                player.last_action.other = i;
                player.last_action.target_name = players[p].username;
                Discard(drawn_card);
                draw_pending = false;
                from_deck = false;
                reveal_pending = true;
                break;
            }
            case ActionType::Swap:
            {
                if (!from_deck || (drawn_card.value != 11 && drawn_card.value != 12)) return false;
                if (!valid(index, action.own) || !valid(action.target, action.other) || action.target == index) return false;
                Swap(action.own, action.target, action.other);
                Discard(drawn_card);
                player.last_action = { EventType::Swap, 1, action.target };
                player.last_action.own = action.own;
                player.last_action.other = action.other;
                player.last_action.target_name = players[action.target].username;
                FinishTurn();
                break;
            }
            default:
            {
                return false;
            }
            }
        }
        ++revision;
        return true;
    }

    Action GetAIAction() const {
        Action action;
        if (!IsCurrentPlayerAI()) return action;
        if (reveal_pending) {
            action.type = ActionType::Continue;
            return action;
        }
        const Player& AI = players[current_player];
        const auto& memory = AI.memory.card_values;
        const auto& own = memory.at(current_player);
        std::map<int, std::vector<int>> groups;
        for (const auto& [index, value] : own) groups[value].push_back(index);
        std::vector<int> best;
        int hand_sum = -1;
        for (const auto& [value, indices] : groups) {
            int sum = value * static_cast<int>(indices.size());
            if (sum > hand_sum) {
                hand_sum = sum;
                best = indices;
            }
        }
        if (!draw_pending) {
            if (CABO_caller == -1 && own.size() == AI.hand.size()) {
                int sum = 0;
                for (const auto& [index, value] : own) sum += value;
                if (sum < 10) {
                    action.type = ActionType::CallCABO;
                    return action;
                }
            }
            if (!discard_pile.empty() && discard_pile.back().value < 7 && hand_sum - discard_pile.back().value > 4) {
                action.type = ActionType::DrawDiscard;
                return action;
            }
            action.type = ActionType::DrawDeck;
            return action;
        }
        if (from_deck) {
            switch (drawn_card.value) {
            case 7:
            case 8:
            {
                for (int i = 0; i < static_cast<int>(AI.hand.size()); ++i) {
                    if (!own.contains(i)) {
                        action.type = ActionType::Peek;
                        action.own = i;
                        return action;
                    }
                }
                break;
            }
            case 9:
            case 10:
            {
                for (int offset = 1; offset < GetPlayerCount(); ++offset) {
                    int p = (current_player + offset) % GetPlayerCount();
                    auto it = memory.find(p);
                    for (int i = 0; i < static_cast<int>(players[p].hand.size()); ++i) {
                        if (it == memory.end() || !it->second.contains(i)) {
                            action.type = ActionType::Spy;
                            action.target = p;
                            action.other = i;
                            return action;
                        }
                    }
                }
                break;
            }
            case 11:
            case 12:
            {
                int high = -1, low = 14;
                for (const auto& [i, value] : own) {
                    if (value > high) {
                        high = value;
                        action.own = i;
                    }
                }
                for (int offset = 1; offset < GetPlayerCount(); ++offset) {
                    int p = (current_player + offset) % GetPlayerCount();
                    auto it = memory.find(p);
                    if (it == memory.end()) continue;
                    for (const auto& [i, value] : it->second) {
                        if (value < low) {
                            low = value;
                            action.target = p;
                            action.other = i;
                        }
                    }
                }
                if (high > low) {
                    action.type = ActionType::Swap;
                    return action;
                }
                break;
            }
            }
        }
        if (!best.empty() && hand_sum > drawn_card.value) {
            action.type = ActionType::Exchange;
            action.indices = best;
        }
        else action.type = ActionType::Discard;
        return action;
    }

    GameView BuildGameView(int viewer) const {
        GameView view;
        view.phase = phase;
        view.revision = revision;
        view.viewer = viewer;
        view.owner = owner_index;
        view.current = current_player;
        view.cabo = CABO_caller;
        view.round = round_number;
        view.deck_count = static_cast<int>(deck.size());
        view.discard_count = static_cast<int>(discard_pile.size());
        if (!discard_pile.empty()) view.discard_top = discard_pile.back().value;
        view.draw_pending = draw_pending;
        view.from_deck = draw_pending && from_deck;
        view.reveal_pending = reveal_pending;
        view.viewer_ready = viewer >= 0 && viewer < GetPlayerCount() && players[viewer].ready_next_round;
        if (draw_pending && (viewer == current_player || !from_deck)) view.drawn_value = drawn_card.value;
        bool reveal_all = phase == Phase::RoundResults || phase == Phase::Results;
        for (const auto& player : players) {
            PlayerView p;
            p.username = player.username;
            p.score = player.score;
            p.last_turn_score = player.last_turn_score;
            p.is_AI = player.is_AI;
            p.last_action = player.last_action;
            for (const auto& card : player.hand) p.hand.push_back(reveal_all || card.face_up ? card.value : -1);
            view.players.push_back(std::move(p));
        }
        if (viewer >= 0 && viewer < GetPlayerCount()) view.reveal_buffer = players[viewer].reveal_buffer;
        view.winners = winners;
        return view;
    }

    int GetOwnerIndex() const { return owner_index; }
    int GetPlayerCount() const { return static_cast<int>(players.size()); }
    int GetCurrentPlayer() const { return current_player; }
    int GetRevision() const { return revision; }
    int GetRoundNumber() const { return round_number; }
    Phase GetPhase() const { return phase; }
    bool IsCurrentPlayerAI() const { return phase == Phase::Playing && current_player >= 0 && current_player < GetPlayerCount() && players[current_player].is_AI; }

private:
    DebugConsole* const console_ptr;
    std::mt19937 gen;
    std::vector<std::string> AI_names = {
        "James", "Michael", "John", "Robert", "David", "William", "Richard", "Joseph",
        "Mary", "Patricia", "Jennifer", "Linda", "Elizabeth", "Barbara", "Susan", "Jessica"
    };
    std::vector<Player> players;
    std::vector<int> winners;
    std::vector<Card> deck, discard_pile;
    Phase phase = Phase::Lobby;
    int revision = 0;
    int owner_index = -1;
    int current_player = -1;
    int CABO_caller = -1;
    int round_number = 0;
    int turn_number = 0;
    bool draw_pending = false;
    bool from_deck = false;
    bool reveal_pending = false;
    Card drawn_card;

    void LogTurnStart() const {
        if (!console_ptr) return;
        console_ptr->Log("========== ROUND ", round_number, " | TURN ", turn_number, " ==========");
        for (int i = 0; i < GetPlayerCount(); ++i) {
            std::string line = "Player " + std::to_string(i) + " | " + players[i].username + " | Hand: [";
            for (size_t j = 0; j < players[i].hand.size(); ++j) {
                if (j) line += ", ";
                line += std::to_string(players[i].hand[j].value);
            }
            line += "]";
            console_ptr->Log(line);
        }
        console_ptr->Log("===============================================");
    }

    void AdvanceRoundIfReady() {
        if (phase != Phase::RoundResults && phase != Phase::RoundPreparation) return;
        if (!std::all_of(players.begin(), players.end(), [](const Player& player) { return player.is_AI || player.ready_next_round; })) return;
        if (phase == Phase::RoundResults) InitializeRound();
        else {
            for (auto& player : players) {
                player.reveal_buffer.clear();
                player.ready_next_round = false;
            }
            phase = Phase::Playing;
            turn_number = 1;
            LogTurnStart();
        }
    }

    std::string UniqueName(const std::string& name) const {
        std::string result = name;
        int suffix = 2;
        while (std::any_of(players.begin(), players.end(), [&](const Player& p) { return p.username == result; })) {
            result = name + " (" + std::to_string(suffix++) + ")";
        }
        return result;
    }

    void Discard(Card card) {
        card.face_up = true;
        discard_pile.push_back(card);
    }

    bool Exchange(const std::vector<int>& indices) {
        auto& hand = players[current_player].hand;
        bool same = true;
        for (int i : indices) if (hand[i].value != hand[indices[0]].value) same = false;
        int new_index = indices.front();
        if (same) {
            for (int i : indices) Discard(hand[i]);
            hand[new_index] = drawn_card;
            for (size_t i = indices.size(); i > 1; --i) hand.erase(hand.begin() + indices[i - 1]);
        }
        else {
            for (int i : indices) hand[i].face_up = true;
            new_index = static_cast<int>(hand.size());
            hand.push_back(drawn_card);
        }
        for (int p = 0; p < GetPlayerCount(); ++p) {
            auto& known = players[p].memory.card_values[current_player];
            if (same) {
                auto& buffer = players[p].reveal_buffer;
                std::erase_if(buffer, [&](const RevealedCard& c) {
                    return c.player == current_player && std::binary_search(indices.begin(), indices.end(), c.index);
                    });
                for (auto& c : buffer) {
                    if (c.player == current_player && c.index >= 0) c.index -= static_cast<int>(std::lower_bound(indices.begin() + 1, indices.end(), c.index) - (indices.begin() + 1));
                }
                std::map<int, int> updated;
                for (const auto& [i, value] : known) {
                    if (std::binary_search(indices.begin(), indices.end(), i)) continue;
                    int removed = static_cast<int>(std::lower_bound(indices.begin() + 1, indices.end(), i) - (indices.begin() + 1));
                    updated[i - removed] = value;
                }
                known = std::move(updated);
            }
            else {
                for (int i : indices) known[i] = hand[i].value;
            }
            if (p == current_player || drawn_card.face_up) known[new_index] = drawn_card.value;
        }
        return same;
    }

    void Swap(int own, int target, int other) {
        std::swap(players[current_player].hand[own], players[target].hand[other]);
        for (auto& player : players) {
            for (auto& c : player.reveal_buffer) {
                if (c.player == current_player && c.index == own) {
                    c.player = target;
                    c.index = other;
                }
                else if (c.player == target && c.index == other) {
                    c.player = current_player;
                    c.index = own;
                }
            }
            auto& a = player.memory.card_values[current_player];
            auto& b = player.memory.card_values[target];
            int av = a.contains(own) ? a[own] : -1;
            int bv = b.contains(other) ? b[other] : -1;
            a.erase(own);
            b.erase(other);
            if (bv != -1) a[own] = bv;
            if (av != -1) b[other] = av;
            if (players[current_player].hand[own].face_up) a[own] = players[current_player].hand[own].value;
            if (players[target].hand[other].face_up) b[other] = players[target].hand[other].value;
        }
    }

    void InitializeRound() {
        phase = Phase::RoundPreparation;
        ++round_number;
        turn_number = 0;
        current_player = 0;
        for (int i = 1; i < GetPlayerCount(); ++i) if (players[i].score > players[current_player].score) current_player = i;
        CABO_caller = -1;
        deck.clear();
        discard_pile.clear();
        for (int value = 0; value <= 13; ++value) {
            int count = value == 0 || value == 13 ? 2 : 4;
            for (int i = 0; i < count; ++i) deck.push_back({ value, false });
        }
        std::shuffle(deck.begin(), deck.end(), gen);
        Discard(deck.back());
        deck.pop_back();
        for (int p = 0; p < GetPlayerCount(); ++p) {
            auto& player = players[p];
            player.hand.clear();
            player.memory.card_values.clear();
            player.reveal_buffer.clear();
            player.last_action = {};
            player.ready_next_round = player.is_AI;
            for (int i = 0; i < 4; ++i) {
                player.hand.push_back(deck.back());
                deck.pop_back();
                if (i < 2) {
                    player.memory.card_values[p][i] = player.hand[i].value;
                    if (!player.is_AI) player.reveal_buffer.push_back({ p, i, player.hand[i].value });
                }
            }
        }
        AdvanceRoundIfReady();
    }

    void FinishTurn() {
        players[current_player].reveal_buffer.clear();
        draw_pending = from_deck = reveal_pending = false;
        drawn_card = {};
        current_player = (current_player + 1) % GetPlayerCount();
        if (!deck.empty() && current_player != CABO_caller) {
            ++turn_number;
            LogTurnStart();
            return;
        }
        EndRound();
        current_player = -1;
        if (std::any_of(players.begin(), players.end(), [](const Player& p) { return p.score > 100; })) {
            phase = Phase::Results;
            std::pair<int, int> best{ players[0].score, players[0].last_turn_score };
            for (const auto& p : players) best = std::min(best, std::pair{ p.score, p.last_turn_score });
            for (int i = 0; i < GetPlayerCount(); ++i) {
                if (std::pair{ players[i].score, players[i].last_turn_score } == best) winners.push_back(i);
                players[i].reveal_buffer.clear();
            }
        }
        else {
            phase = Phase::RoundResults;
            for (auto& player : players) player.ready_next_round = player.is_AI;
            AdvanceRoundIfReady();
        }
    }

    void EndRound() {
        int bomb = -1;
        for (int i = 0; i < GetPlayerCount(); ++i) {
            auto& p = players[i];
            int n12 = 0, n13 = 0;
            p.last_turn_score = 0;
            for (const auto& card : p.hand) {
                p.last_turn_score += card.value;
                if (card.value == 12) ++n12;
                if (card.value == 13) ++n13;
            }
            if (p.hand.size() == 4 && n12 == 2 && n13 == 2) bomb = i;
        }
        if (bomb != -1) {
            for (int i = 0; i < GetPlayerCount(); ++i) players[i].last_turn_score = i == bomb ? 0 : 50;
        }
        else if (CABO_caller != -1) {
            auto& caller = players[CABO_caller];
            int minimum = caller.last_turn_score;
            for (const auto& p : players) minimum = std::min(minimum, p.last_turn_score);
            caller.last_turn_score = caller.last_turn_score == minimum ? 0 : caller.last_turn_score + 10;
        }
        for (auto& p : players) {
            p.score += p.last_turn_score;
            if (!p.has_used_score_reduction && p.score == 100) {
                p.score = 50;
                p.has_used_score_reduction = true;
            }
        }
    }
};
