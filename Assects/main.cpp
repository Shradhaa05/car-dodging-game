#include <SFML/Graphics.hpp>
#include <SFML/Window.hpp>
#include <SFML/System.hpp>
#include <SFML/Audio.hpp>
#include <iostream>
#include <vector>
#include <string>
#include <ctime>
#include <cstdlib>

// --- Constants and Enums ---
const int WINDOW_WIDTH = 800;
const int WINDOW_HEIGHT = 800;
const int LANE_COUNT = 4;
const int ROAD_WIDTH = 600; // Road is narrower than window to allow for grass
const int ROAD_OFFSET = (WINDOW_WIDTH - ROAD_WIDTH) / 2;
const int LANE_WIDTH = ROAD_WIDTH / LANE_COUNT;
const float PLAYER_SPEED = 400.0f;
const float INITIAL_ENEMY_SPEED = 250.0f;
const float SPEED_INCREMENT = 12.0f;

enum class GameState { Menu, Playing, Paused, GameOver };
enum class Difficulty { Easy, Medium, Hard };

// --- Base Car Class ---
class Car {
protected:
    sf::Sprite sprite;
    sf::Texture texture;
    float speed;

public:
    Car() : speed(0) {}
    virtual ~Car() {}

    bool loadTexture(const std::string& path) {
        if (!texture.loadFromFile(path)) {
            return false;
        }
        sprite.setTexture(texture);
        // Center origin
        sf::FloatRect bounds = sprite.getLocalBounds();
        sprite.setOrigin(bounds.width / 2, bounds.height / 2);
        return true;
    }

    void setScale(float factor) {
        sprite.setScale(factor, factor);
    }

    void setPosition(float x, float y) {
        sprite.setPosition(x, y);
    }

    sf::Vector2f getPosition() const {
        return sprite.getPosition();
    }

    sf::FloatRect getBounds() const {
        // Return a slightly smaller rectangle for more forgiving collisions
        sf::FloatRect bounds = sprite.getGlobalBounds();
        return sf::FloatRect(bounds.left + bounds.width * 0.1f, 
                            bounds.top + bounds.height * 0.1f, 
                            bounds.width * 0.8f, 
                            bounds.height * 0.8f);
    }

    virtual void update(float deltaTime) = 0;
    
    void draw(sf::RenderWindow& window) {
        window.draw(sprite);
    }
};

// --- Player Car Class ---
class PlayerCar : public Car {
public:
    PlayerCar() {
        speed = PLAYER_SPEED;
    }

    void update(float deltaTime) override {
        sf::Vector2f movement(0.0f, 0.0f);

        if (sf::Keyboard::isKeyPressed(sf::Keyboard::W) || sf::Keyboard::isKeyPressed(sf::Keyboard::Up))
            movement.y -= 1.0f;
        if (sf::Keyboard::isKeyPressed(sf::Keyboard::S) || sf::Keyboard::isKeyPressed(sf::Keyboard::Down))
            movement.y += 1.0f;
        if (sf::Keyboard::isKeyPressed(sf::Keyboard::A) || sf::Keyboard::isKeyPressed(sf::Keyboard::Left))
            movement.x -= 1.0f;
        if (sf::Keyboard::isKeyPressed(sf::Keyboard::D) || sf::Keyboard::isKeyPressed(sf::Keyboard::Right))
            movement.x += 1.0f;

        // Normalize movement
        if (movement.x != 0 || movement.y != 0) {
            float length = std::sqrt(movement.x * movement.x + movement.y * movement.y);
            movement /= length;
        }

        sf::Vector2f newPos = sprite.getPosition() + movement * speed * deltaTime;

        // Boundary checks (Stay on road)
        float carWidth = getBounds().width;
        float carHeight = getBounds().height;

        if (newPos.x < ROAD_OFFSET + carWidth / 2) newPos.x = ROAD_OFFSET + carWidth / 2;
        if (newPos.x > ROAD_OFFSET + ROAD_WIDTH - carWidth / 2) newPos.x = ROAD_OFFSET + ROAD_WIDTH - carWidth / 2;
        if (newPos.y < carHeight / 2) newPos.y = carHeight / 2;
        if (newPos.y > WINDOW_HEIGHT - carHeight / 2) newPos.y = WINDOW_HEIGHT - carHeight / 2;

        sprite.setPosition(newPos);
    }
};

// --- Enemy Car Class ---
class EnemyCar : public Car {
public:
    EnemyCar(float s) {
        speed = s;
    }

    void update(float deltaTime) override {
        sprite.move(0, speed * deltaTime);
    }

    bool isOffScreen() const {
        return sprite.getPosition().y > WINDOW_HEIGHT + 100;
    }
};

// --- Game Engine Class ---
class Game {
private:
    sf::RenderWindow window;
    GameState state;
    Difficulty difficulty;
    PlayerCar player;
    std::vector<EnemyCar*> enemies;
    sf::Font font;
    sf::Text uiText;
    
    // Audio elements
    sf::Music backgroundMusic;
    sf::SoundBuffer crashBuffer, clickBuffer, moveBuffer;
    sf::Sound crashSound, clickSound, moveSound;
    bool audioEnabled;

    float score;
    float spawnTimer;
    float spawnInterval;
    float currentEnemySpeed;
    
    // Textures available: WhiteCar, RedCar1, RedCar2, YellowCar1, YellowCar2, YellowCar3
    std::vector<std::string> enemyTextures = {
        "Assets 2/RedCar1.png", "Assets 2/RedCar2.png", 
        "Assets 2/YellowCar1.png", "Assets 2/YellowCar2.png", "Assets 2/YellowCar3.png"
    };

public:
    Game() : window(sf::VideoMode(WINDOW_WIDTH, WINDOW_HEIGHT), "Highway Dodger"), 
             state(GameState::Menu), difficulty(Difficulty::Medium), score(0), 
             spawnTimer(0), spawnInterval(1.5f), currentEnemySpeed(INITIAL_ENEMY_SPEED) {
        
        window.setFramerateLimit(60);
        
        // Load Font
        if (!font.loadFromFile("/System/Library/Fonts/Supplemental/Arial.ttf")) {
            std::cerr << "Failed to load font" << std::endl;
        }
        
        uiText.setFont(font);
        uiText.setCharacterSize(24);
        uiText.setFillColor(sf::Color::White);

        // Load Audio
        audioEnabled = true;
        if (backgroundMusic.openFromFile("Assets 2/background.ogg")) {
            backgroundMusic.setLoop(true);
            backgroundMusic.setVolume(30);
        } else {
            audioEnabled = false;
        }

        if (crashBuffer.loadFromFile("Assets 2/crash.wav")) crashSound.setBuffer(crashBuffer);
        if (clickBuffer.loadFromFile("Assets 2/click.wav")) clickSound.setBuffer(clickBuffer);
        if (moveBuffer.loadFromFile("Assets 2/move.wav")) {
            moveSound.setBuffer(moveBuffer);
            moveSound.setLoop(true);
            moveSound.setVolume(20);
        }

        resetGame();
    }

    ~Game() {
        clearEnemies();
    }

    void resetGame() {
        score = 0;
        spawnTimer = 0;
        clearEnemies();
        
        if (!player.loadTexture("Assets 2/WhiteCar.png")) {
            std::cerr << "Failed to load player texture" << std::endl;
        }
        player.setScale(0.65f); // Refined, balanced size
        player.setPosition(WINDOW_WIDTH / 2, WINDOW_HEIGHT - 120);

        // Adjust settings based on difficulty
        switch (difficulty) {
            case Difficulty::Easy:
                spawnInterval = 2.0f;
                currentEnemySpeed = 150.0f;
                break;
            case Difficulty::Medium:
                spawnInterval = 1.2f;
                currentEnemySpeed = 250.0f;
                break;
            case Difficulty::Hard:
                spawnInterval = 0.8f;
                currentEnemySpeed = 350.0f;
                break;
        }
    }

    void clearEnemies() {
        for (auto enemy : enemies) delete enemy;
        enemies.clear();
    }

    void spawnEnemy() {
        int lane = std::rand() % LANE_COUNT;
        float x = ROAD_OFFSET + lane * LANE_WIDTH + LANE_WIDTH / 2;
        
        EnemyCar* enemy = new EnemyCar(currentEnemySpeed);
        std::string texPath = enemyTextures[std::rand() % enemyTextures.size()];
        if (enemy->loadTexture(texPath)) {
            enemy->setScale(0.65f); // Refined, balanced size
            enemy->setPosition(x, -200);
            enemies.push_back(enemy);
        } else {
            delete enemy;
        }
    }

    void handleInput() {
        sf::Event event;
        while (window.pollEvent(event)) {
            if (event.type == sf::Event::Closed)
                window.close();

            if (event.type == sf::Event::KeyPressed) {
                if (state == GameState::Menu) {
                    if (event.key.code == sf::Keyboard::E) {
                        if (audioEnabled) clickSound.play();
                        difficulty = Difficulty::Easy;
                        resetGame();
                        state = GameState::Playing;
                        if (audioEnabled) backgroundMusic.play();
                    } else if (event.key.code == sf::Keyboard::M) {
                        if (audioEnabled) clickSound.play();
                        difficulty = Difficulty::Medium;
                        resetGame();
                        state = GameState::Playing;
                        if (audioEnabled) backgroundMusic.play();
                    } else if (event.key.code == sf::Keyboard::H) {
                        if (audioEnabled) clickSound.play();
                        difficulty = Difficulty::Hard;
                        resetGame();
                        state = GameState::Playing;
                        if (audioEnabled) backgroundMusic.play();
                    }
                } else if (state == GameState::Playing) {
                    if (event.key.code == sf::Keyboard::P) {
                        state = GameState::Paused;
                        if (audioEnabled) backgroundMusic.pause();
                    }
                } else if (state == GameState::Paused) {
                    if (event.key.code == sf::Keyboard::P) {
                        state = GameState::Playing;
                        if (audioEnabled) backgroundMusic.play();
                    }
                } else if (state == GameState::GameOver) {
                    if (event.key.code == sf::Keyboard::R) {
                        if (audioEnabled) clickSound.play();
                        resetGame();
                        state = GameState::Menu;
                    }
                }
            }
        }
    }

    void update(sf::Time deltaTime) {
        if (state == GameState::Playing) {
            float dt = deltaTime.asSeconds();
            player.update(dt);

            // Engine sound logic
            if (audioEnabled) {
                if (sf::Keyboard::isKeyPressed(sf::Keyboard::W) || sf::Keyboard::isKeyPressed(sf::Keyboard::A) || 
                    sf::Keyboard::isKeyPressed(sf::Keyboard::S) || sf::Keyboard::isKeyPressed(sf::Keyboard::D) ||
                    sf::Keyboard::isKeyPressed(sf::Keyboard::Up) || sf::Keyboard::isKeyPressed(sf::Keyboard::Down) ||
                    sf::Keyboard::isKeyPressed(sf::Keyboard::Left) || sf::Keyboard::isKeyPressed(sf::Keyboard::Right)) {
                    if (moveSound.getStatus() != sf::Sound::Playing) moveSound.play();
                } else {
                    moveSound.stop();
                }
            }

            spawnTimer += dt;
            if (spawnTimer >= spawnInterval) {
                spawnEnemy();
                spawnTimer = 0;
                // Increase difficulty slowly
                currentEnemySpeed += SPEED_INCREMENT * dt;
                if (spawnInterval > 0.4f) spawnInterval -= 0.005f;
            }

            for (int i = enemies.size() - 1; i >= 0; --i) {
                enemies[i]->update(dt);
                
                // Collision check
                if (player.getBounds().intersects(enemies[i]->getBounds())) {
                    state = GameState::GameOver;
                    if (audioEnabled) {
                        backgroundMusic.stop();
                        moveSound.stop();
                        crashSound.play();
                    }
                }

                if (enemies[i]->isOffScreen()) {
                    delete enemies[i];
                    enemies.erase(enemies.begin() + i);
                    score += 10;
                }
            }
            score += dt * 5; // Passive score over time
        }
    }

    void drawRoad(float dt) {
        // Subtle background color
        window.clear(sf::Color(30, 30, 30));

        // Grass/Sidewalk with better tones
        sf::RectangleShape leftGrass(sf::Vector2f(ROAD_OFFSET, WINDOW_HEIGHT));
        leftGrass.setFillColor(sf::Color(46, 125, 50)); // Material Green
        leftGrass.setPosition(0, 0);
        window.draw(leftGrass);

        sf::RectangleShape rightGrass(sf::Vector2f(ROAD_OFFSET, WINDOW_HEIGHT));
        rightGrass.setFillColor(sf::Color(46, 125, 50));
        rightGrass.setPosition(ROAD_OFFSET + ROAD_WIDTH, 0);
        window.draw(rightGrass);

        // Asphalt with a sleek charcoal tone
        sf::RectangleShape road(sf::Vector2f(ROAD_WIDTH, WINDOW_HEIGHT));
        road.setFillColor(sf::Color(50, 50, 50));
        road.setPosition(ROAD_OFFSET, 0);
        window.draw(road);

        // Clean white shoulders
        sf::RectangleShape leftLine(sf::Vector2f(4, WINDOW_HEIGHT));
        leftLine.setFillColor(sf::Color(255, 255, 255, 200));
        leftLine.setPosition(ROAD_OFFSET + 5, 0);
        window.draw(leftLine);

        sf::RectangleShape rightLine(sf::Vector2f(4, WINDOW_HEIGHT));
        rightLine.setFillColor(sf::Color(255, 255, 255, 200));
        rightLine.setPosition(ROAD_OFFSET + ROAD_WIDTH - 9, 0);
        window.draw(rightLine);

        // Lane markings (Minimalist Dashed)
        static float dashOffset = 0;
        dashOffset += currentEnemySpeed * dt;
        if (dashOffset > 100) dashOffset = 0;

        for (int i = 1; i < LANE_COUNT; ++i) {
            float x = ROAD_OFFSET + i * LANE_WIDTH;
            for (float y = -100 + dashOffset; y < WINDOW_HEIGHT; y += 100) {
                sf::RectangleShape dash(sf::Vector2f(2, 40));
                dash.setFillColor(sf::Color(255, 255, 255, 100)); // Faded white
                dash.setPosition(x - 1, y);
                window.draw(dash);
            }
        }
    }

    void render() {
        drawRoad(0.016f);

        if (state == GameState::Playing || state == GameState::Paused || state == GameState::GameOver) {
            player.draw(window);
            for (auto enemy : enemies) enemy->draw(window);

            // Modern Horizontal HUD - Top Center
            float hudWidth = 650;
            float hudHeight = 40;
            sf::RectangleShape hudBg(sf::Vector2f(hudWidth, hudHeight));
            hudBg.setFillColor(sf::Color(0, 0, 0, 160));
            hudBg.setOutlineThickness(1);
            hudBg.setOutlineColor(sf::Color(255, 255, 255, 50));
            hudBg.setOrigin(hudWidth / 2, 0);
            hudBg.setPosition(WINDOW_WIDTH / 2, 10);
            window.draw(hudBg);

            // Difficulty Color & Name
            sf::Color diffColor = sf::Color::Yellow;
            std::string diffStr = "MEDIUM";
            if (difficulty == Difficulty::Easy) { diffColor = sf::Color(76, 175, 80); diffStr = "EASY"; }
            else if (difficulty == Difficulty::Hard) { diffColor = sf::Color(244, 67, 54); diffStr = "HARD"; }

            auto drawStat = [&](const std::string& label, const std::string& value, float x, sf::Color valColor) {
                uiText.setCharacterSize(14);
                uiText.setFillColor(sf::Color(180, 180, 180));
                uiText.setString(label);
                uiText.setOrigin(0, 0);
                uiText.setPosition(x, 22);
                window.draw(uiText);

                uiText.setFillColor(valColor);
                uiText.setString(value);
                uiText.setPosition(x + uiText.getLocalBounds().width + 30, 22); // Label offset
                // Re-adjust for exact positioning
                uiText.setString(value);
                uiText.setPosition(x + 55, 22);
                window.draw(uiText);
            };

            float startX = WINDOW_WIDTH / 2 - hudWidth / 2 + 30;
            drawStat("SCORE", std::to_string((int)score), startX, sf::Color::White);
            drawStat("MODE", diffStr, startX + 150, diffColor);
            
            int speedLevel = (int)((currentEnemySpeed - INITIAL_ENEMY_SPEED) / 50) + 1;
            drawStat("LEVEL", std::to_string(speedLevel), startX + 300, sf::Color(255, 235, 59)); // Yellow
            drawStat("SPEED", std::to_string((int)currentEnemySpeed), startX + 450, sf::Color(3, 169, 244)); // Light Blue
        }

        if (state == GameState::Menu) {
            // Dark overlay for menu
            sf::RectangleShape overlay(sf::Vector2f(WINDOW_WIDTH, WINDOW_HEIGHT));
            overlay.setFillColor(sf::Color(0, 0, 0, 150));
            window.draw(overlay);

            sf::Text menuText;
            menuText.setFont(font);
            menuText.setCharacterSize(70);
            menuText.setFillColor(sf::Color::White);
            menuText.setOutlineThickness(3);
            menuText.setOutlineColor(sf::Color::Black);
            menuText.setString("HIGHWAY DODGER");
            menuText.setOrigin(menuText.getLocalBounds().width / 2, 0);
            menuText.setPosition(WINDOW_WIDTH / 2, 100);
            window.draw(menuText);

            auto drawButton = [&](const std::string& label, sf::Color color, float y, const std::string& key) {
                sf::RectangleShape btn(sf::Vector2f(300, 60));
                btn.setFillColor(sf::Color(50, 50, 50));
                btn.setOutlineThickness(2);
                btn.setOutlineColor(color);
                btn.setOrigin(150, 30);
                btn.setPosition(WINDOW_WIDTH / 2, y);
                window.draw(btn);

                sf::Text opt;
                opt.setFont(font);
                opt.setCharacterSize(24);
                opt.setFillColor(sf::Color::White);
                opt.setString("[" + key + "] " + label);
                opt.setOrigin(opt.getLocalBounds().width / 2, opt.getLocalBounds().height / 2 + 5);
                opt.setPosition(WINDOW_WIDTH / 2, y);
                window.draw(opt);
            };

            drawButton("EASY", sf::Color::Green, 350, "E");
            drawButton("MEDIUM", sf::Color::Yellow, 430, "M");
            drawButton("HARD", sf::Color::Red, 510, "H");
            
            sf::Text subText;
            subText.setFont(font);
            subText.setCharacterSize(18);
            subText.setString("Use WASD or Arrows to Drive");
            subText.setOrigin(subText.getLocalBounds().width / 2, 0);
            subText.setPosition(WINDOW_WIDTH / 2, 650);
            window.draw(subText);
        } else if (state == GameState::Paused) {
            sf::Text pauseText;
            pauseText.setFont(font);
            pauseText.setCharacterSize(60);
            pauseText.setString("PAUSED");
            pauseText.setOrigin(pauseText.getLocalBounds().width / 2, pauseText.getLocalBounds().height / 2);
            pauseText.setPosition(WINDOW_WIDTH / 2, WINDOW_HEIGHT / 2);
            window.draw(pauseText);
        } else if (state == GameState::GameOver) {
            sf::Text goText;
            goText.setFont(font);
            goText.setCharacterSize(60);
            goText.setFillColor(sf::Color::Red);
            goText.setString("GAME OVER");
            goText.setOrigin(goText.getLocalBounds().width / 2, goText.getLocalBounds().height / 2);
            goText.setPosition(WINDOW_WIDTH / 2, WINDOW_HEIGHT / 2 - 50);
            window.draw(goText);

            uiText.setString("Final Score: " + std::to_string((int)score));
            uiText.setOrigin(uiText.getLocalBounds().width / 2, 0);
            uiText.setPosition(WINDOW_WIDTH / 2, WINDOW_HEIGHT / 2 + 20);
            window.draw(uiText);

            sf::Text restartText;
            restartText.setFont(font);
            restartText.setCharacterSize(24);
            restartText.setString("Press [R] to Restart");
            restartText.setOrigin(restartText.getLocalBounds().width / 2, 0);
            restartText.setPosition(WINDOW_WIDTH / 2, WINDOW_HEIGHT / 2 + 70);
            window.draw(restartText);
        }

        window.display();
    }

    void run() {
        sf::Clock clock;
        while (window.isOpen()) {
            sf::Time deltaTime = clock.restart();
            handleInput();
            update(deltaTime);
            render();
        }
    }
};

int main() {
    std::srand(static_cast<unsigned int>(std::time(nullptr)));
    Game game;
    game.run();
    return 0;
}
