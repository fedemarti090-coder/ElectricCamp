#ifndef UNICODE
#define UNICODE
#endif

#ifndef NOMINMAX
#define NOMINMAX
#endif

#define VK_USE_PLATFORM_WIN32_KHR
#include <windows.h>
#include <windowsx.h>
#include <vulkan/vulkan.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

struct Charge
{
    float x, y;
    float q;
    float pad;
};

struct LineVertex
{
    float x, y;
    float r, g, b;
};

class WinINIT
{
private:
    enum ShaderResourceId : int
    {
        FIELD_SHADER_RESOURCE = 101,
        VERTEX_SHADER_RESOURCE = 102,
        FRAGMENT_SHADER_RESOURCE = 103
    };

    VkInstance instance = VK_NULL_HANDLE;
    VkSurfaceKHR surface = VK_NULL_HANDLE;

    VkPhysicalDevice physicalDevice = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    VkQueue graphicsQueue = VK_NULL_HANDLE;

    VkSwapchainKHR swapChain = VK_NULL_HANDLE;
    std::vector<VkImage> swapChainImages;
    std::vector<VkImageView> swapChainImageViews;
    VkFormat swapChainImageFormat = VK_FORMAT_B8G8R8A8_UNORM;
    VkExtent2D swapChainExtent{};

    VkImage computeImage = VK_NULL_HANDLE;
    VkDeviceMemory computeImageMemory = VK_NULL_HANDLE;
    VkImageView computeImageView = VK_NULL_HANDLE;

    static constexpr uint32_t MAX_CHARGES = 256;
    VkBuffer chargeBuffer = VK_NULL_HANDLE;
    VkDeviceMemory chargeBufferMemory = VK_NULL_HANDLE;
    void *chargeBufferMapped = nullptr;

    VkDescriptorSetLayout descriptorSetLayout = VK_NULL_HANDLE;
    VkDescriptorPool descriptorPool = VK_NULL_HANDLE;
    VkDescriptorSet descriptorSet = VK_NULL_HANDLE;

    VkPipelineLayout computePipelineLayout = VK_NULL_HANDLE;
    VkPipeline computePipeline = VK_NULL_HANDLE;

    static constexpr size_t MAX_LINE_VERTICES = 600000;
    VkRenderPass lineRenderPass = VK_NULL_HANDLE;
    std::vector<VkFramebuffer> lineFramebuffers;
    VkPipelineLayout linePipelineLayout = VK_NULL_HANDLE;
    VkPipeline linePipeline = VK_NULL_HANDLE;
    VkBuffer lineVertexBuffer = VK_NULL_HANDLE;
    VkDeviceMemory lineVertexMemory = VK_NULL_HANDLE;
    void *lineVertexMapped = nullptr;

    VkCommandPool commandPool = VK_NULL_HANDLE;
    VkCommandBuffer commandBuffer = VK_NULL_HANDLE;
    VkSemaphore imageAvailableSemaphore = VK_NULL_HANDLE;
    VkSemaphore renderFinishedSemaphore = VK_NULL_HANDLE;
    VkFence inFlightFence = VK_NULL_HANDLE;
    uint32_t queueFamilyIndex = UINT32_MAX;

    int width = 1200;
    int height = 800;
    bool framebufferResized = false;
    bool windowMinimized = false;
    bool interactiveResize = false;

    int draggedChargeIndex = -1;
    bool isDragging = false;
    int hoveredChargeIndex = -1;
    bool trackingMouseLeave = false;
    int wheelDeltaRemainder = 0;
    int wheelChargeIndex = -1;
    static constexpr ULONGLONG CLEAR_SCENE_HOLD_MS = 1500;
    bool trashButtonPressed = false;
    bool trashButtonCancelled = false;
    bool pointerOverTrash = false;
    ULONGLONG trashButtonPressTime = 0;

    bool isTrashButtonHit(float mx, float my) const
    {
        float sceneWidth = static_cast<float>(width);
        float sceneHeight = static_cast<float>(height);
        constexpr float buttonSize = 52.0f;
        constexpr float margin = 14.0f;
        float left = sceneWidth - buttonSize - margin;
        float top = sceneHeight - buttonSize - margin;
        return mx >= left && mx <= left + buttonSize &&
               my >= top && my <= top + buttonSize;
    }

    void clearScene()
    {
        charges.clear();
        hoveredChargeIndex = -1;
        draggedChargeIndex = -1;
        wheelChargeIndex = -1;
        wheelDeltaRemainder = 0;
        isDragging = false;
    }

    int findChargeAt(float mx, float my, float grabRadius = 15.0f) const
    {
        float rSq = grabRadius * grabRadius;
        int bestIdx = -1;
        float bestDistSq = rSq;

        for (int i = static_cast<int>(charges.size()) - 1; i >= 0; --i)
        {
            float dx = mx - charges[i].x;
            float dy = my - charges[i].y;
            float dSq = dx * dx + dy * dy;
            if (dSq <= bestDistSq)
            {
                bestDistSq = dSq;
                bestIdx = i;
            }
        }
        return bestIdx;
    }

    void handleMouseWheel(HWND hwnd, WPARAM wParam, LPARAM lParam)
    {
        POINT cursorPos{GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam)};
        if (!ScreenToClient(hwnd, &cursorPos))
            return;

        int hit = findChargeAt(static_cast<float>(cursorPos.x), static_cast<float>(cursorPos.y));
        if (hit < 0)
        {
            hoveredChargeIndex = -1;
            wheelDeltaRemainder = 0;
            wheelChargeIndex = -1;
            return;
        }
        hoveredChargeIndex = hit;

        if (hit != wheelChargeIndex)
        {
            wheelDeltaRemainder = 0;
            wheelChargeIndex = hit;
        }

        wheelDeltaRemainder += GET_WHEEL_DELTA_WPARAM(wParam);
        int chargeSteps = wheelDeltaRemainder / WHEEL_DELTA;
        wheelDeltaRemainder %= WHEEL_DELTA;
        charges[hit].q += static_cast<float>(chargeSteps);
    }

    void handleMouseDown(HWND hwnd, float mx, float my, float newChargeValue)
    {
        pointerOverTrash = isTrashButtonHit(mx, my);
        if (pointerOverTrash)
        {
            hoveredChargeIndex = -1;
            if (newChargeValue > 0.0f)
            {
                trashButtonPressed = true;
                trashButtonCancelled = false;
                trashButtonPressTime = GetTickCount64();
                SetCapture(hwnd);
            }
            return;
        }

        int hit = findChargeAt(mx, my, 15.0f);
        if (hit >= 0)
        {
            hoveredChargeIndex = hit;
            draggedChargeIndex = hit;
            isDragging = true;
            SetCapture(hwnd);
            return;
        }

        if (charges.size() < MAX_CHARGES)
        {
            charges.push_back({mx, my, newChargeValue, 0.0f});
            draggedChargeIndex = static_cast<int>(charges.size()) - 1;
            hoveredChargeIndex = draggedChargeIndex;
            isDragging = true;
            SetCapture(hwnd);
        }
    }

    void handleMouseMove(float mx, float my)
    {
        pointerOverTrash = isTrashButtonHit(mx, my);
        if (trashButtonPressed)
        {
            if (!pointerOverTrash)
                trashButtonCancelled = true;
            hoveredChargeIndex = -1;
            return;
        }

        if (!isDragging || draggedChargeIndex < 0 || draggedChargeIndex >= static_cast<int>(charges.size()))
        {
            hoveredChargeIndex = findChargeAt(mx, my);
            return;
        }

        float maxX = static_cast<float>(swapChainExtent.width > 0 ? swapChainExtent.width : static_cast<uint32_t>(width));
        float maxY = static_cast<float>(swapChainExtent.height > 0 ? swapChainExtent.height : static_cast<uint32_t>(height));

        charges[draggedChargeIndex].x = std::clamp(mx, 0.0f, maxX);
        charges[draggedChargeIndex].y = std::clamp(my, 0.0f, maxY);
        hoveredChargeIndex = draggedChargeIndex;
    }

    void updateClearSceneHold(HWND hwnd)
    {
        if (!trashButtonPressed || trashButtonCancelled ||
            GetTickCount64() - trashButtonPressTime < CLEAR_SCENE_HOLD_MS)
        {
            return;
        }

        clearScene();
        trashButtonPressed = false;
        trashButtonCancelled = false;
        if (GetCapture() == hwnd)
            ReleaseCapture();
    }

    void handleMouseUp(HWND hwnd, float mx, float my)
    {
        pointerOverTrash = isTrashButtonHit(mx, my);
        if (trashButtonPressed)
        {
            if (!pointerOverTrash)
                trashButtonCancelled = true;
            if (!trashButtonCancelled &&
                GetTickCount64() - trashButtonPressTime >= CLEAR_SCENE_HOLD_MS)
            {
                clearScene();
            }
            trashButtonPressed = false;
            trashButtonCancelled = false;
            if (GetCapture() == hwnd)
                ReleaseCapture();
            return;
        }

        if (isDragging)
        {
            if (pointerOverTrash &&
                draggedChargeIndex >= 0 &&
                draggedChargeIndex < static_cast<int>(charges.size()))
            {
                charges.erase(charges.begin() + draggedChargeIndex);
                hoveredChargeIndex = -1;
                wheelChargeIndex = -1;
                wheelDeltaRemainder = 0;
            }
            else
            {
                hoveredChargeIndex = findChargeAt(mx, my);
            }

            isDragging = false;
            draggedChargeIndex = -1;
            if (GetCapture() == hwnd)
                ReleaseCapture();
        }
    }

    static void evalField(const std::vector<Charge> &charges, float px, float py, float &ex, float &ey)
    {
        ex = 0.0f;
        ey = 0.0f;
        for (const auto &c : charges)
        {
            float dx = px - c.x;
            float dy = py - c.y;
            float distSq = dx * dx + dy * dy + 36.0f;
            float invDist3 = 1.0f / (distSq * std::sqrt(distSq));
            ex += c.q * dx * invDist3;
            ey += c.q * dy * invDist3;
        }
    }

    static bool evalUnitField(const std::vector<Charge> &charges, float px, float py, float sign, float &ux, float &uy)
    {
        float ex, ey;
        evalField(charges, px, py, ex, ey);
        ex *= sign;
        ey *= sign;
        float len = std::sqrt(ex * ex + ey * ey);
        if (len < 1e-9f)
            return false;
        ux = ex / len;
        uy = ey / len;
        return true;
    }

    static void pushArrowHead(std::vector<LineVertex> &verts, float tipX, float tipY, float dirX, float dirY,
                              float len, float r, float g, float b)
    {
        constexpr float angle = 2.61799388f;
        float c = std::cos(angle);
        float s = std::sin(angle);

        float lx = dirX * c - dirY * s;
        float ly = dirX * s + dirY * c;

        float rx = dirX * c + dirY * s;
        float ry = -dirX * s + dirY * c;

        verts.push_back({tipX, tipY, r, g, b});
        verts.push_back({tipX + lx * len, tipY + ly * len, r, g, b});

        verts.push_back({tipX, tipY, r, g, b});
        verts.push_back({tipX + rx * len, tipY + ry * len, r, g, b});
    }

    void buildFaradayLines(const std::vector<Charge> &charges, std::vector<LineVertex> &outVerts) const
    {
        outVerts.clear();
        if (charges.empty())
            return;

        bool hasPositive = false;
        for (const auto &c : charges)
        {
            if (c.q > 0.0f)
            {
                hasPositive = true;
                break;
            }
        }

        const float traceSign = hasPositive ? 1.0f : -1.0f;
        const float stepSize = 3.5f;
        const int maxSteps = 550;
        const int arrowEvery = 60;
        constexpr float pi = 3.14159265f;

        for (size_t idx = 0; idx < charges.size(); ++idx)
        {
            const auto &src = charges[idx];
            if ((hasPositive && src.q <= 0.0f) || (!hasPositive && src.q >= 0.0f))
                continue;

            constexpr float raysPerCoulomb = 16.0f;
            int numRays = std::clamp(static_cast<int>(std::abs(src.q) * raysPerCoulomb), 1, 72);
            float startRadius = 9.5f;

            for (int rIdx = 0; rIdx < numRays; ++rIdx)
            {
                float theta = (2.0f * pi * static_cast<float>(rIdx)) / static_cast<float>(numRays);
                float px = src.x + startRadius * std::cos(theta);
                float py = src.y + startRadius * std::sin(theta);

                for (int step = 0; step < maxSteps; ++step)
                {
                    if (px < 0.0f || px >= static_cast<float>(swapChainExtent.width) ||
                        py < 0.0f || py >= static_cast<float>(swapChainExtent.height))
                    {
                        break;
                    }

                    bool hitTarget = false;
                    for (size_t j = 0; j < charges.size(); ++j)
                    {
                        if (j == idx)
                            continue;
                        if (charges[j].q * traceSign < 0.0f)
                        {
                            float dx = px - charges[j].x;
                            float dy = py - charges[j].y;
                            if (dx * dx + dy * dy < 8.5f * 8.5f)
                            {
                                hitTarget = true;
                                break;
                            }
                        }
                    }
                    if (hitTarget)
                        break;

                    float k1x, k1y;
                    if (!evalUnitField(charges, px, py, traceSign, k1x, k1y))
                        break;

                    float midX = px + 0.5f * stepSize * k1x;
                    float midY = py + 0.5f * stepSize * k1y;

                    float k2x, k2y;
                    if (!evalUnitField(charges, midX, midY, traceSign, k2x, k2y))
                        break;

                    float nx = px + stepSize * k2x;
                    float ny = py + stepSize * k2y;

                    if (outVerts.size() + 8 >= MAX_LINE_VERTICES)
                        return;

                    float cr = hasPositive ? 0.96f : 0.45f;
                    float cg = hasPositive ? 0.86f : 0.82f;
                    float cb = hasPositive ? 0.45f : 1.00f;

                    outVerts.push_back({px, py, cr, cg, cb});
                    outVerts.push_back({nx, ny, cr, cg, cb});

                    if (step > 14 && (step % arrowEvery == 0))
                    {
                        float arrowDirX = hasPositive ? k2x : -k2x;
                        float arrowDirY = hasPositive ? k2y : -k2y;
                        pushArrowHead(outVerts, nx, ny, arrowDirX, arrowDirY, 7.5f, 1.0f, 0.96f, 0.75f);
                    }

                    px = nx;
                    py = ny;
                }
            }
        }
    }

    static uint8_t chargeGlyphRow(char glyph, int row)
    {
        static constexpr uint8_t digits[10][7] = {
            {0x0E, 0x11, 0x13, 0x15, 0x19, 0x11, 0x0E},
            {0x04, 0x0C, 0x04, 0x04, 0x04, 0x04, 0x0E},
            {0x0E, 0x11, 0x01, 0x02, 0x04, 0x08, 0x1F},
            {0x1E, 0x01, 0x01, 0x0E, 0x01, 0x01, 0x1E},
            {0x02, 0x06, 0x0A, 0x12, 0x1F, 0x02, 0x02},
            {0x1F, 0x10, 0x10, 0x1E, 0x01, 0x01, 0x1E},
            {0x0E, 0x10, 0x10, 0x1E, 0x11, 0x11, 0x0E},
            {0x1F, 0x01, 0x02, 0x04, 0x08, 0x08, 0x08},
            {0x0E, 0x11, 0x11, 0x0E, 0x11, 0x11, 0x0E},
            {0x0E, 0x11, 0x11, 0x0F, 0x01, 0x01, 0x0E}};

        if (glyph >= '0' && glyph <= '9')
            return digits[glyph - '0'][row];

        if (glyph == '+')
        {
            constexpr uint8_t plus[7] = {0x04, 0x04, 0x04, 0x1F, 0x04, 0x04, 0x04};
            return plus[row];
        }
        if (glyph == '-')
            return row == 3 ? 0x1F : 0;
        if (glyph == 'C')
        {
            constexpr uint8_t letterC[7] = {0x0E, 0x11, 0x10, 0x10, 0x10, 0x11, 0x0E};
            return letterC[row];
        }
        return 0;
    }

    void appendBitmapText(std::vector<LineVertex> &vertices, const std::string &text,
                          float x, float y, float offset, float r, float g, float b) const
    {
        constexpr float pixelSize = 2.0f;
        constexpr float charAdvance = 12.0f;

        for (size_t charIndex = 0; charIndex < text.size(); ++charIndex)
        {
            for (int row = 0; row < 7; ++row)
            {
                uint8_t bits = chargeGlyphRow(text[charIndex], row);
                for (int column = 0; column < 5; ++column)
                {
                    if ((bits & (1u << (4 - column))) == 0)
                        continue;
                    if (vertices.size() + 2 > MAX_LINE_VERTICES)
                        return;

                    float left = x + static_cast<float>(charIndex) * charAdvance +
                                 static_cast<float>(column) * pixelSize + offset;
                    float top = y + static_cast<float>(row) * pixelSize + offset;
                    vertices.push_back({left, top, r, g, b});
                    vertices.push_back({left + pixelSize, top, r, g, b});
                }
            }
        }
    }

    void appendHoveredChargeLabel(std::vector<LineVertex> &vertices) const
    {
        if (hoveredChargeIndex < 0 || hoveredChargeIndex >= static_cast<int>(charges.size()))
            return;

        const Charge &charge = charges[hoveredChargeIndex];
        int value = static_cast<int>(std::lround(charge.q));
        std::string text = (value > 0 ? "+" : "") + std::to_string(value) + "C";
        float textWidth = static_cast<float>(text.size()) * 12.0f - 2.0f;

        float x = charge.x + 12.0f;
        if (x + textWidth + 2.0f > static_cast<float>(swapChainExtent.width))
            x = charge.x - textWidth - 12.0f;

        float y = charge.y - 7.0f;
        if (y < 2.0f)
            y = charge.y + 10.0f;

        float maxX = std::max(2.0f, static_cast<float>(swapChainExtent.width) - textWidth - 2.0f);
        float maxY = std::max(2.0f, static_cast<float>(swapChainExtent.height) - 16.0f);
        x = std::clamp(x, 2.0f, maxX);
        y = std::clamp(y, 2.0f, maxY);

        appendBitmapText(vertices, text, x, y, 1.0f, 0.02f, 0.03f, 0.05f);
        appendBitmapText(vertices, text, x, y, 0.0f, 1.0f, 0.96f, 0.78f);
    }

    static void appendUiLine(std::vector<LineVertex> &vertices,
                             float x1, float y1, float x2, float y2,
                             float r, float g, float b)
    {
        if (vertices.size() + 2 > MAX_LINE_VERTICES)
            return;
        vertices.push_back({x1, y1, r, g, b});
        vertices.push_back({x2, y2, r, g, b});
    }

    void appendTrashButton(std::vector<LineVertex> &vertices) const
    {
        if (swapChainExtent.width == 0 || swapChainExtent.height == 0)
            return;

        constexpr float buttonSize = 52.0f;
        constexpr float margin = 14.0f;
        float left = static_cast<float>(swapChainExtent.width) - buttonSize - margin;
        float top = static_cast<float>(swapChainExtent.height) - buttonSize - margin;
        float r = 0.78f, g = 0.84f, b = 0.92f;

        if (trashButtonPressed && !trashButtonCancelled)
        {
            r = 1.0f;
            g = 0.62f;
            b = 0.30f;
        }
        else if (pointerOverTrash && !trashButtonCancelled)
        {
            r = 1.0f;
            g = 0.38f;
            b = 0.34f;
        }

        appendUiLine(vertices, left + 2.0f, top + 2.0f, left + buttonSize - 2.0f, top + 2.0f, 0.10f, 0.13f, 0.18f);
        appendUiLine(vertices, left + buttonSize - 2.0f, top + 2.0f, left + buttonSize - 2.0f, top + buttonSize - 2.0f, 0.10f, 0.13f, 0.18f);
        appendUiLine(vertices, left + buttonSize - 2.0f, top + buttonSize - 2.0f, left + 2.0f, top + buttonSize - 2.0f, 0.10f, 0.13f, 0.18f);
        appendUiLine(vertices, left + 2.0f, top + buttonSize - 2.0f, left + 2.0f, top + 2.0f, 0.10f, 0.13f, 0.18f);

        appendUiLine(vertices, left + 14.0f, top + 17.0f, left + 38.0f, top + 17.0f, r, g, b);
        appendUiLine(vertices, left + 21.0f, top + 13.0f, left + 31.0f, top + 13.0f, r, g, b);
        appendUiLine(vertices, left + 24.0f, top + 13.0f, left + 24.0f, top + 10.0f, r, g, b);
        appendUiLine(vertices, left + 24.0f, top + 10.0f, left + 28.0f, top + 10.0f, r, g, b);
        appendUiLine(vertices, left + 28.0f, top + 10.0f, left + 28.0f, top + 13.0f, r, g, b);
        appendUiLine(vertices, left + 17.0f, top + 19.0f, left + 19.0f, top + 39.0f, r, g, b);
        appendUiLine(vertices, left + 19.0f, top + 39.0f, left + 33.0f, top + 39.0f, r, g, b);
        appendUiLine(vertices, left + 33.0f, top + 39.0f, left + 35.0f, top + 19.0f, r, g, b);
        appendUiLine(vertices, left + 23.0f, top + 22.0f, left + 23.0f, top + 35.0f, r, g, b);
        appendUiLine(vertices, left + 27.0f, top + 22.0f, left + 27.0f, top + 35.0f, r, g, b);
        appendUiLine(vertices, left + 31.0f, top + 22.0f, left + 31.0f, top + 35.0f, r, g, b);

        appendUiLine(vertices, left + 9.0f, top + 46.0f, left + 43.0f, top + 46.0f, 0.18f, 0.20f, 0.24f);
        if (trashButtonPressed && !trashButtonCancelled)
        {
            float elapsed = static_cast<float>(GetTickCount64() - trashButtonPressTime);
            float progress = std::clamp(elapsed / static_cast<float>(CLEAR_SCENE_HOLD_MS), 0.0f, 1.0f);
            appendUiLine(vertices, left + 9.0f, top + 46.0f,
                         left + 9.0f + 34.0f * progress, top + 46.0f,
                         1.0f, 0.62f, 0.30f);
        }
    }

    uint32_t findGraphicsAndComputeQueueFamily(VkPhysicalDevice physDevice)
    {
        uint32_t queueFamilyCount = 0;
        vkGetPhysicalDeviceQueueFamilyProperties(physDevice, &queueFamilyCount, nullptr);

        std::vector<VkQueueFamilyProperties> queueFamilies(queueFamilyCount);
        vkGetPhysicalDeviceQueueFamilyProperties(physDevice, &queueFamilyCount, queueFamilies.data());

        uint32_t i = 0;
        for (const auto &queueFamily : queueFamilies)
        {
            VkBool32 presentSupport = VK_FALSE;
            vkGetPhysicalDeviceSurfaceSupportKHR(physDevice, i, surface, &presentSupport);

            if ((queueFamily.queueFlags & VK_QUEUE_GRAPHICS_BIT) &&
                (queueFamily.queueFlags & VK_QUEUE_COMPUTE_BIT) &&
                presentSupport)
            {
                return i;
            }
            i++;
        }

        throw std::runtime_error("Nessuna coda grafica+compute trovata sulla GPU!");
    }

    uint32_t findMemoryType(uint32_t typeFilter, VkMemoryPropertyFlags properties)
    {
        VkPhysicalDeviceMemoryProperties memProperties;
        vkGetPhysicalDeviceMemoryProperties(physicalDevice, &memProperties);

        for (uint32_t i = 0; i < memProperties.memoryTypeCount; i++)
        {
            if ((typeFilter & (1 << i)) &&
                (memProperties.memoryTypes[i].propertyFlags & properties) == properties)
            {
                return i;
            }
        }

        throw std::runtime_error("Memoria GPU compatibile non trovata!");
    }

    VkShaderModule createShaderModule(int resourceId, const std::string &filename)
    {
        HINSTANCE module = GetModuleHandleW(nullptr);
        HRSRC resource = FindResourceW(module, MAKEINTRESOURCEW(resourceId), RT_RCDATA);
        if (resource == nullptr)
        {
            throw std::runtime_error("Risorsa shader non trovata: " + filename);
        }

        DWORD resourceSize = SizeofResource(module, resource);
        HGLOBAL loadedResource = LoadResource(module, resource);
        const void *resourceBytes = loadedResource != nullptr ? LockResource(loadedResource) : nullptr;
        if (resourceBytes == nullptr || resourceSize == 0 ||
            resourceSize % sizeof(uint32_t) != 0)
        {
            throw std::runtime_error("Risorsa shader non valida: " + filename);
        }

        std::vector<uint32_t> shaderCode(resourceSize / sizeof(uint32_t));
        std::memcpy(shaderCode.data(), resourceBytes, resourceSize);

        VkShaderModuleCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
        createInfo.codeSize = resourceSize;
        createInfo.pCode = shaderCode.data();

        VkShaderModule shaderModule;
        if (vkCreateShaderModule(device, &createInfo, nullptr, &shaderModule) != VK_SUCCESS)
        {
            throw std::runtime_error("Errore creazione ShaderModule!");
        }
        return shaderModule;
    }

    struct SwapChainSupportDetails
    {
        VkSurfaceCapabilitiesKHR capabilities;
        std::vector<VkSurfaceFormatKHR> formats;
        std::vector<VkPresentModeKHR> presentModes;
    };

    SwapChainSupportDetails querySwapChainSupport(VkPhysicalDevice physDevice)
    {
        SwapChainSupportDetails details;
        vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physDevice, surface, &details.capabilities);

        uint32_t formatCount;
        vkGetPhysicalDeviceSurfaceFormatsKHR(physDevice, surface, &formatCount, nullptr);
        if (formatCount != 0)
        {
            details.formats.resize(formatCount);
            vkGetPhysicalDeviceSurfaceFormatsKHR(physDevice, surface, &formatCount, details.formats.data());
        }

        uint32_t presentModeCount;
        vkGetPhysicalDeviceSurfacePresentModesKHR(physDevice, surface, &presentModeCount, nullptr);
        if (presentModeCount != 0)
        {
            details.presentModes.resize(presentModeCount);
            vkGetPhysicalDeviceSurfacePresentModesKHR(physDevice, surface, &presentModeCount, details.presentModes.data());
        }

        return details;
    }

    VkSurfaceFormatKHR chooseSwapSurfaceFormat(const std::vector<VkSurfaceFormatKHR> &availableFormats)
    {
        for (const auto &availableFormat : availableFormats)
        {
            if (availableFormat.format == VK_FORMAT_B8G8R8A8_UNORM &&
                availableFormat.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
            {
                return availableFormat;
            }
        }
        return availableFormats[0];
    }

    VkPresentModeKHR chooseSwapPresentMode(const std::vector<VkPresentModeKHR> &availablePresentModes)
    {
        for (const auto &availablePresentMode : availablePresentModes)
        {
            if (availablePresentMode == VK_PRESENT_MODE_FIFO_KHR)
            {
                return availablePresentMode;
            }
        }
        return VK_PRESENT_MODE_IMMEDIATE_KHR;
    }

    VkExtent2D chooseSwapExtent(const VkSurfaceCapabilitiesKHR &capabilities)
    {
        if (capabilities.currentExtent.width != UINT32_MAX)
        {
            return capabilities.currentExtent;
        }
        else
        {
            VkExtent2D actualExtent = {static_cast<uint32_t>(width), static_cast<uint32_t>(height)};
            actualExtent.width = std::max(capabilities.minImageExtent.width, std::min(capabilities.maxImageExtent.width, actualExtent.width));
            actualExtent.height = std::max(capabilities.minImageExtent.height, std::min(capabilities.maxImageExtent.height, actualExtent.height));
            return actualExtent;
        }
    }

    void createSwapChain()
    {
        SwapChainSupportDetails swapChainSupport = querySwapChainSupport(physicalDevice);

        VkSurfaceFormatKHR surfaceFormat = chooseSwapSurfaceFormat(swapChainSupport.formats);
        VkPresentModeKHR presentMode = chooseSwapPresentMode(swapChainSupport.presentModes);
        VkExtent2D extent = chooseSwapExtent(swapChainSupport.capabilities);

        uint32_t imageCount = swapChainSupport.capabilities.minImageCount + 1;
        if (swapChainSupport.capabilities.maxImageCount > 0 && imageCount > swapChainSupport.capabilities.maxImageCount)
        {
            imageCount = swapChainSupport.capabilities.maxImageCount;
        }

        VkSwapchainCreateInfoKHR createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
        createInfo.surface = surface;
        createInfo.minImageCount = imageCount;
        createInfo.imageFormat = surfaceFormat.format;
        createInfo.imageColorSpace = surfaceFormat.colorSpace;
        createInfo.imageExtent = extent;
        createInfo.imageArrayLayers = 1;
        createInfo.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_DST_BIT;

        createInfo.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
        createInfo.preTransform = swapChainSupport.capabilities.currentTransform;
        createInfo.compositeAlpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
        createInfo.presentMode = presentMode;
        createInfo.clipped = VK_TRUE;
        createInfo.oldSwapchain = VK_NULL_HANDLE;

        if (vkCreateSwapchainKHR(device, &createInfo, nullptr, &swapChain) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare la Swapchain!");
        }

        vkGetSwapchainImagesKHR(device, swapChain, &imageCount, nullptr);
        swapChainImages.resize(imageCount);
        vkGetSwapchainImagesKHR(device, swapChain, &imageCount, swapChainImages.data());

        swapChainImageFormat = surfaceFormat.format;
        swapChainExtent = extent;

        swapChainImageViews.resize(swapChainImages.size());
        for (size_t i = 0; i < swapChainImages.size(); ++i)
        {
            VkImageViewCreateInfo viewInfo{};
            viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
            viewInfo.image = swapChainImages[i];
            viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
            viewInfo.format = swapChainImageFormat;
            viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

            if (vkCreateImageView(device, &viewInfo, nullptr, &swapChainImageViews[i]) != VK_SUCCESS)
            {
                throw std::runtime_error("Impossibile creare Swapchain ImageView!");
            }
        }
    }

    void initLinePipeline()
    {
        VkAttachmentDescription colorAttachment{};
        colorAttachment.format = swapChainImageFormat;
        colorAttachment.samples = VK_SAMPLE_COUNT_1_BIT;
        colorAttachment.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
        colorAttachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
        colorAttachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
        colorAttachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
        colorAttachment.initialLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
        colorAttachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;

        VkAttachmentReference colorRef{0, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL};

        VkSubpassDescription subpass{};
        subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
        subpass.colorAttachmentCount = 1;
        subpass.pColorAttachments = &colorRef;

        VkRenderPassCreateInfo rpInfo{};
        rpInfo.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
        rpInfo.attachmentCount = 1;
        rpInfo.pAttachments = &colorAttachment;
        rpInfo.subpassCount = 1;
        rpInfo.pSubpasses = &subpass;

        if (vkCreateRenderPass(device, &rpInfo, nullptr, &lineRenderPass) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare lineRenderPass!");
        }

        lineFramebuffers.resize(swapChainImageViews.size());
        for (size_t i = 0; i < swapChainImageViews.size(); ++i)
        {
            VkFramebufferCreateInfo fbInfo{};
            fbInfo.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
            fbInfo.renderPass = lineRenderPass;
            fbInfo.attachmentCount = 1;
            fbInfo.pAttachments = &swapChainImageViews[i];
            fbInfo.width = swapChainExtent.width;
            fbInfo.height = swapChainExtent.height;
            fbInfo.layers = 1;

            if (vkCreateFramebuffer(device, &fbInfo, nullptr, &lineFramebuffers[i]) != VK_SUCCESS)
            {
                throw std::runtime_error("Impossibile creare lineFramebuffer!");
            }
        }

        VkShaderModule vertModule = createShaderModule(VERTEX_SHADER_RESOURCE, "line.vert.spv");
        VkShaderModule fragModule = createShaderModule(FRAGMENT_SHADER_RESOURCE, "line.frag.spv");

        VkPipelineShaderStageCreateInfo stages[2]{};
        stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
        stages[0].module = vertModule;
        stages[0].pName = "main";

        stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
        stages[1].module = fragModule;
        stages[1].pName = "main";

        VkVertexInputBindingDescription bindingDesc{};
        bindingDesc.binding = 0;
        bindingDesc.stride = sizeof(LineVertex);
        bindingDesc.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

        VkVertexInputAttributeDescription attrDescs[2]{};
        attrDescs[0] = {0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(LineVertex, x)};
        attrDescs[1] = {1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(LineVertex, r)};

        VkPipelineVertexInputStateCreateInfo vertexInput{};
        vertexInput.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
        vertexInput.vertexBindingDescriptionCount = 1;
        vertexInput.pVertexBindingDescriptions = &bindingDesc;
        vertexInput.vertexAttributeDescriptionCount = 2;
        vertexInput.pVertexAttributeDescriptions = attrDescs;

        VkPipelineInputAssemblyStateCreateInfo inputAssembly{};
        inputAssembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
        inputAssembly.topology = VK_PRIMITIVE_TOPOLOGY_LINE_LIST;

        VkViewport viewport{0.0f, 0.0f, static_cast<float>(swapChainExtent.width), static_cast<float>(swapChainExtent.height), 0.0f, 1.0f};
        VkRect2D scissor{{0, 0}, swapChainExtent};

        VkPipelineViewportStateCreateInfo viewportState{};
        viewportState.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
        viewportState.viewportCount = 1;
        viewportState.pViewports = &viewport;
        viewportState.scissorCount = 1;
        viewportState.pScissors = &scissor;

        VkPipelineRasterizationStateCreateInfo rasterizer{};
        rasterizer.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
        rasterizer.polygonMode = VK_POLYGON_MODE_FILL;
        rasterizer.lineWidth = 1.5f;
        rasterizer.cullMode = VK_CULL_MODE_NONE;
        rasterizer.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;

        VkPipelineMultisampleStateCreateInfo multisampling{};
        multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
        multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

        VkPipelineColorBlendAttachmentState colorBlendAttachment{};
        colorBlendAttachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        colorBlendAttachment.blendEnable = VK_FALSE;

        VkPipelineColorBlendStateCreateInfo colorBlending{};
        colorBlending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
        colorBlending.attachmentCount = 1;
        colorBlending.pAttachments = &colorBlendAttachment;

        VkPushConstantRange pushRange{VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(float) * 2};
        VkPipelineLayoutCreateInfo plInfo{};
        plInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plInfo.pushConstantRangeCount = 1;
        plInfo.pPushConstantRanges = &pushRange;

        if (vkCreatePipelineLayout(device, &plInfo, nullptr, &linePipelineLayout) != VK_SUCCESS)
        {
            vkDestroyShaderModule(device, fragModule, nullptr);
            vkDestroyShaderModule(device, vertModule, nullptr);
            throw std::runtime_error("Impossibile creare linePipelineLayout!");
        }

        VkGraphicsPipelineCreateInfo pipeInfo{};
        pipeInfo.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
        pipeInfo.stageCount = 2;
        pipeInfo.pStages = stages;
        pipeInfo.pVertexInputState = &vertexInput;
        pipeInfo.pInputAssemblyState = &inputAssembly;
        pipeInfo.pViewportState = &viewportState;
        pipeInfo.pRasterizationState = &rasterizer;
        pipeInfo.pMultisampleState = &multisampling;
        pipeInfo.pColorBlendState = &colorBlending;
        pipeInfo.layout = linePipelineLayout;
        pipeInfo.renderPass = lineRenderPass;
        pipeInfo.subpass = 0;

        if (vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipeInfo, nullptr, &linePipeline) != VK_SUCCESS)
        {
            vkDestroyShaderModule(device, fragModule, nullptr);
            vkDestroyShaderModule(device, vertModule, nullptr);
            throw std::runtime_error("Impossibile creare linePipeline!");
        }

        vkDestroyShaderModule(device, fragModule, nullptr);
        vkDestroyShaderModule(device, vertModule, nullptr);

        VkDeviceSize vbSize = sizeof(LineVertex) * MAX_LINE_VERTICES;
        VkBufferCreateInfo vbInfo{};
        vbInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        vbInfo.size = vbSize;
        vbInfo.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
        vbInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        if (vkCreateBuffer(device, &vbInfo, nullptr, &lineVertexBuffer) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare lineVertexBuffer!");
        }

        VkMemoryRequirements memReqs;
        vkGetBufferMemoryRequirements(device, lineVertexBuffer, &memReqs);

        VkMemoryAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memReqs.size;
        allocInfo.memoryTypeIndex = findMemoryType(
            memReqs.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

        if (vkAllocateMemory(device, &allocInfo, nullptr, &lineVertexMemory) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile allocare lineVertexMemory!");
        }
        vkBindBufferMemory(device, lineVertexBuffer, lineVertexMemory, 0);
        vkMapMemory(device, lineVertexMemory, 0, vbSize, 0, &lineVertexMapped);
    }

    void initComputeResources(uint32_t queueFamilyIndex)
    {
        VkImageCreateInfo imgInfo{};
        imgInfo.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
        imgInfo.imageType = VK_IMAGE_TYPE_2D;
        imgInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
        imgInfo.extent = {swapChainExtent.width, swapChainExtent.height, 1};
        imgInfo.mipLevels = 1;
        imgInfo.arrayLayers = 1;
        imgInfo.samples = VK_SAMPLE_COUNT_1_BIT;
        imgInfo.tiling = VK_IMAGE_TILING_OPTIMAL;
        imgInfo.usage = VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
        imgInfo.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

        if (vkCreateImage(device, &imgInfo, nullptr, &computeImage) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare computeImage!");
        }

        VkMemoryRequirements memReqs;
        vkGetImageMemoryRequirements(device, computeImage, &memReqs);

        VkMemoryAllocateInfo allocInfo{};
        allocInfo.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
        allocInfo.allocationSize = memReqs.size;
        allocInfo.memoryTypeIndex = findMemoryType(memReqs.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

        if (vkAllocateMemory(device, &allocInfo, nullptr, &computeImageMemory) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile allocare memoria per computeImage!");
        }
        vkBindImageMemory(device, computeImage, computeImageMemory, 0);

        VkImageViewCreateInfo viewInfo{};
        viewInfo.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
        viewInfo.image = computeImage;
        viewInfo.viewType = VK_IMAGE_VIEW_TYPE_2D;
        viewInfo.format = VK_FORMAT_R8G8B8A8_UNORM;
        viewInfo.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};

        if (vkCreateImageView(device, &viewInfo, nullptr, &computeImageView) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare computeImageView!");
        }

        VkDeviceSize bufferSize = sizeof(Charge) * MAX_CHARGES;
        VkBufferCreateInfo bufInfo{};
        bufInfo.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
        bufInfo.size = bufferSize;
        bufInfo.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
        bufInfo.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

        if (vkCreateBuffer(device, &bufInfo, nullptr, &chargeBuffer) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare chargeBuffer!");
        }

        vkGetBufferMemoryRequirements(device, chargeBuffer, &memReqs);
        allocInfo.allocationSize = memReqs.size;
        allocInfo.memoryTypeIndex = findMemoryType(
            memReqs.memoryTypeBits,
            VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);

        if (vkAllocateMemory(device, &allocInfo, nullptr, &chargeBufferMemory) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile allocare memoria per chargeBuffer!");
        }
        vkBindBufferMemory(device, chargeBuffer, chargeBufferMemory, 0);
        vkMapMemory(device, chargeBufferMemory, 0, bufferSize, 0, &chargeBufferMapped);

        VkDescriptorSetLayoutBinding bindings[2]{};
        bindings[0] = {0, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};
        bindings[1] = {1, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr};

        VkDescriptorSetLayoutCreateInfo layoutInfo{};
        layoutInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
        layoutInfo.bindingCount = 2;
        layoutInfo.pBindings = bindings;

        if (vkCreateDescriptorSetLayout(device, &layoutInfo, nullptr, &descriptorSetLayout) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare DescriptorSetLayout!");
        }

        VkDescriptorPoolSize poolSizes[2] = {
            {VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1},
            {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1}};

        VkDescriptorPoolCreateInfo poolInfo{};
        poolInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
        poolInfo.maxSets = 1;
        poolInfo.poolSizeCount = 2;
        poolInfo.pPoolSizes = poolSizes;

        if (vkCreateDescriptorPool(device, &poolInfo, nullptr, &descriptorPool) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare DescriptorPool!");
        }

        VkDescriptorSetAllocateInfo dsAllocInfo{};
        dsAllocInfo.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
        dsAllocInfo.descriptorPool = descriptorPool;
        dsAllocInfo.descriptorSetCount = 1;
        dsAllocInfo.pSetLayouts = &descriptorSetLayout;

        if (vkAllocateDescriptorSets(device, &dsAllocInfo, &descriptorSet) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile allocare DescriptorSet!");
        }

        VkDescriptorImageInfo descImgInfo{VK_NULL_HANDLE, computeImageView, VK_IMAGE_LAYOUT_GENERAL};
        VkDescriptorBufferInfo descBufInfo{chargeBuffer, 0, bufferSize};

        VkWriteDescriptorSet writes[2]{};
        writes[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[0].dstSet = descriptorSet;
        writes[0].dstBinding = 0;
        writes[0].descriptorCount = 1;
        writes[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        writes[0].pImageInfo = &descImgInfo;

        writes[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[1].dstSet = descriptorSet;
        writes[1].dstBinding = 1;
        writes[1].descriptorCount = 1;
        writes[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        writes[1].pBufferInfo = &descBufInfo;

        vkUpdateDescriptorSets(device, 2, writes, 0, nullptr);

        VkPushConstantRange pushRange{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(uint32_t) + sizeof(float)};
        VkPipelineLayoutCreateInfo plLayoutInfo{};
        plLayoutInfo.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
        plLayoutInfo.setLayoutCount = 1;
        plLayoutInfo.pSetLayouts = &descriptorSetLayout;
        plLayoutInfo.pushConstantRangeCount = 1;
        plLayoutInfo.pPushConstantRanges = &pushRange;

        if (vkCreatePipelineLayout(device, &plLayoutInfo, nullptr, &computePipelineLayout) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare ComputePipelineLayout!");
        }

        VkShaderModule compModule = createShaderModule(FIELD_SHADER_RESOURCE, "field.comp.spv");
        VkComputePipelineCreateInfo pipeInfo{};
        pipeInfo.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
        pipeInfo.stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
        pipeInfo.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
        pipeInfo.stage.module = compModule;
        pipeInfo.stage.pName = "main";
        pipeInfo.layout = computePipelineLayout;

        if (vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipeInfo, nullptr, &computePipeline) != VK_SUCCESS)
        {
            vkDestroyShaderModule(device, compModule, nullptr);
            throw std::runtime_error("Impossibile creare ComputePipeline!");
        }
        vkDestroyShaderModule(device, compModule, nullptr);

        initLinePipeline();

        VkCommandPoolCreateInfo cmdPoolInfo{};
        cmdPoolInfo.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        cmdPoolInfo.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        cmdPoolInfo.queueFamilyIndex = queueFamilyIndex;

        if (vkCreateCommandPool(device, &cmdPoolInfo, nullptr, &commandPool) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare CommandPool!");
        }

        VkCommandBufferAllocateInfo cmdAllocInfo{};
        cmdAllocInfo.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        cmdAllocInfo.commandPool = commandPool;
        cmdAllocInfo.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        cmdAllocInfo.commandBufferCount = 1;

        if (vkAllocateCommandBuffers(device, &cmdAllocInfo, &commandBuffer) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile allocare CommandBuffer!");
        }

        VkSemaphoreCreateInfo semInfo{VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO};
        VkFenceCreateInfo fenceInfo{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, nullptr, VK_FENCE_CREATE_SIGNALED_BIT};

        if (vkCreateSemaphore(device, &semInfo, nullptr, &imageAvailableSemaphore) != VK_SUCCESS ||
            vkCreateSemaphore(device, &semInfo, nullptr, &renderFinishedSemaphore) != VK_SUCCESS ||
            vkCreateFence(device, &fenceInfo, nullptr, &inFlightFence) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare oggetti di sincronizzazione!");
        }
    }

    void recordImageBarrier(VkCommandBuffer cmd, VkImage img, VkImageLayout oldL, VkImageLayout newL,
                            VkAccessFlags srcAccess, VkAccessFlags dstAccess,
                            VkPipelineStageFlags srcStage, VkPipelineStageFlags dstStage)
    {
        VkImageMemoryBarrier barrier{};
        barrier.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
        barrier.oldLayout = oldL;
        barrier.newLayout = newL;
        barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        barrier.image = img;
        barrier.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        barrier.srcAccessMask = srcAccess;
        barrier.dstAccessMask = dstAccess;

        vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &barrier);
    }

    void drawFrame(const std::vector<Charge> currentCharges)
    {
        vkWaitForFences(device, 1, &inFlightFence, VK_TRUE, UINT64_MAX);

        uint32_t imageIndex;
        VkResult acquireResult = vkAcquireNextImageKHR(
            device, swapChain, UINT64_MAX, imageAvailableSemaphore, VK_NULL_HANDLE, &imageIndex);
        if (acquireResult == VK_ERROR_OUT_OF_DATE_KHR)
        {
            framebufferResized = true;
            return;
        }
        if (acquireResult != VK_SUCCESS && acquireResult != VK_SUBOPTIMAL_KHR)
        {
            throw std::runtime_error("Impossibile acquisire un'immagine dalla swapchain!");
        }

        vkResetFences(device, 1, &inFlightFence);

        uint32_t activeCharges = std::min(static_cast<uint32_t>(currentCharges.size()), MAX_CHARGES);
        if (activeCharges > 0)
        {
            std::memcpy(chargeBufferMapped, currentCharges.data(), sizeof(Charge) * activeCharges);
        }

        std::vector<LineVertex> lineVerts;
        buildFaradayLines(currentCharges, lineVerts);
        appendHoveredChargeLabel(lineVerts);
        appendTrashButton(lineVerts);
        if (!lineVerts.empty())
        {
            std::memcpy(lineVertexMapped, lineVerts.data(), sizeof(LineVertex) * lineVerts.size());
        }

        vkResetCommandBuffer(commandBuffer, 0);
        VkCommandBufferBeginInfo beginInfo{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        vkBeginCommandBuffer(commandBuffer, &beginInfo);

        recordImageBarrier(
            commandBuffer, computeImage,
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL,
            0, VK_ACCESS_SHADER_WRITE_BIT,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT);

        vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, computePipeline);
        vkCmdBindDescriptorSets(commandBuffer, VK_PIPELINE_BIND_POINT_COMPUTE, computePipelineLayout, 0, 1, &descriptorSet, 0, nullptr);

        struct PushData
        {
            uint32_t count;
            float scale;
        } pc = {activeCharges, 12000.0f};

        vkCmdPushConstants(commandBuffer, computePipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(PushData), &pc);
        vkCmdDispatch(commandBuffer, (swapChainExtent.width + 15) / 16, (swapChainExtent.height + 15) / 16, 1);

        recordImageBarrier(
            commandBuffer, computeImage,
            VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            VK_ACCESS_SHADER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT,
            VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

        recordImageBarrier(
            commandBuffer, swapChainImages[imageIndex],
            VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            0, VK_ACCESS_TRANSFER_WRITE_BIT,
            VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);

        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[1] = {static_cast<int32_t>(swapChainExtent.width), static_cast<int32_t>(swapChainExtent.height), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[1] = {static_cast<int32_t>(swapChainExtent.width), static_cast<int32_t>(swapChainExtent.height), 1};

        vkCmdBlitImage(
            commandBuffer,
            computeImage, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
            swapChainImages[imageIndex], VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
            1, &blit, VK_FILTER_NEAREST);

        recordImageBarrier(
            commandBuffer, swapChainImages[imageIndex],
            VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
            VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT,
            VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT);

        VkRenderPassBeginInfo rpBegin{};
        rpBegin.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
        rpBegin.renderPass = lineRenderPass;
        rpBegin.framebuffer = lineFramebuffers[imageIndex];
        rpBegin.renderArea = {{0, 0}, swapChainExtent};

        vkCmdBeginRenderPass(commandBuffer, &rpBegin, VK_SUBPASS_CONTENTS_INLINE);

        if (!lineVerts.empty())
        {
            vkCmdBindPipeline(commandBuffer, VK_PIPELINE_BIND_POINT_GRAPHICS, linePipeline);
            float screenSize[2] = {static_cast<float>(swapChainExtent.width), static_cast<float>(swapChainExtent.height)};
            vkCmdPushConstants(commandBuffer, linePipelineLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(screenSize), screenSize);

            VkDeviceSize offset = 0;
            vkCmdBindVertexBuffers(commandBuffer, 0, 1, &lineVertexBuffer, &offset);
            vkCmdDraw(commandBuffer, static_cast<uint32_t>(lineVerts.size()), 1, 0, 0);
        }

        vkCmdEndRenderPass(commandBuffer);
        vkEndCommandBuffer(commandBuffer);

        VkPipelineStageFlags waitStages[] = {VK_PIPELINE_STAGE_TRANSFER_BIT};
        VkSubmitInfo submitInfo{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        submitInfo.waitSemaphoreCount = 1;
        submitInfo.pWaitSemaphores = &imageAvailableSemaphore;
        submitInfo.pWaitDstStageMask = waitStages;
        submitInfo.commandBufferCount = 1;
        submitInfo.pCommandBuffers = &commandBuffer;
        submitInfo.signalSemaphoreCount = 1;
        submitInfo.pSignalSemaphores = &renderFinishedSemaphore;

        if (vkQueueSubmit(graphicsQueue, 1, &submitInfo, inFlightFence) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile inviare il frame alla coda Vulkan!");
        }

        VkPresentInfoKHR presentInfo{VK_STRUCTURE_TYPE_PRESENT_INFO_KHR};
        presentInfo.waitSemaphoreCount = 1;
        presentInfo.pWaitSemaphores = &renderFinishedSemaphore;
        presentInfo.swapchainCount = 1;
        presentInfo.pSwapchains = &swapChain;
        presentInfo.pImageIndices = &imageIndex;
        VkResult presentResult = vkQueuePresentKHR(graphicsQueue, &presentInfo);
        if (presentResult == VK_ERROR_OUT_OF_DATE_KHR ||
            presentResult == VK_SUBOPTIMAL_KHR ||
            acquireResult == VK_SUBOPTIMAL_KHR)
        {
            framebufferResized = true;
        }
        else if (presentResult != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile presentare il frame Vulkan!");
        }
    }

    void initVulkan(HWND hwnd, HINSTANCE hInstance)
    {
        VkApplicationInfo appInfo{};
        appInfo.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
        appInfo.pApplicationName = "Win32 Vulkan Faraday Visualizer";
        appInfo.applicationVersion = VK_MAKE_VERSION(1, 0, 0);
        appInfo.apiVersion = VK_API_VERSION_1_2;

        std::vector<const char *> extensions = {
            VK_KHR_SURFACE_EXTENSION_NAME,
            VK_KHR_WIN32_SURFACE_EXTENSION_NAME};

        VkInstanceCreateInfo createInfo{};
        createInfo.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
        createInfo.pApplicationInfo = &appInfo;
        createInfo.enabledExtensionCount = static_cast<uint32_t>(extensions.size());
        createInfo.ppEnabledExtensionNames = extensions.data();

        if (vkCreateInstance(&createInfo, nullptr, &instance) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare l'istanza Vulkan!");
        }

        VkWin32SurfaceCreateInfoKHR surfaceCreateInfo{};
        surfaceCreateInfo.sType = VK_STRUCTURE_TYPE_WIN32_SURFACE_CREATE_INFO_KHR;
        surfaceCreateInfo.hwnd = hwnd;
        surfaceCreateInfo.hinstance = hInstance;

        if (vkCreateWin32SurfaceKHR(instance, &surfaceCreateInfo, nullptr, &surface) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare la superficie Vulkan per Win32!");
        }

        uint32_t deviceCount = 0;
        vkEnumeratePhysicalDevices(instance, &deviceCount, nullptr);
        if (deviceCount == 0)
        {
            throw std::runtime_error("Nessuna scheda video con supporto Vulkan trovata!");
        }

        std::vector<VkPhysicalDevice> devices(deviceCount);
        vkEnumeratePhysicalDevices(instance, &deviceCount, devices.data());
        physicalDevice = devices[0];

        queueFamilyIndex = findGraphicsAndComputeQueueFamily(physicalDevice);

        float queuePriority = 1.0f;
        VkDeviceQueueCreateInfo queueCreateInfo{};
        queueCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
        queueCreateInfo.queueFamilyIndex = queueFamilyIndex;
        queueCreateInfo.queueCount = 1;
        queueCreateInfo.pQueuePriorities = &queuePriority;

        std::vector<const char *> deviceExtensions = {
            VK_KHR_SWAPCHAIN_EXTENSION_NAME};

        VkDeviceCreateInfo deviceCreateInfo{};
        deviceCreateInfo.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
        deviceCreateInfo.queueCreateInfoCount = 1;
        deviceCreateInfo.pQueueCreateInfos = &queueCreateInfo;
        deviceCreateInfo.enabledExtensionCount = static_cast<uint32_t>(deviceExtensions.size());
        deviceCreateInfo.ppEnabledExtensionNames = deviceExtensions.data();

        if (vkCreateDevice(physicalDevice, &deviceCreateInfo, nullptr, &device) != VK_SUCCESS)
        {
            throw std::runtime_error("Impossibile creare il Logical Device di Vulkan!");
        }

        vkGetDeviceQueue(device, queueFamilyIndex, 0, &graphicsQueue);

        createSwapChain();
        initComputeResources(queueFamilyIndex);
        framebufferResized = false;
    }

    void cleanupDeviceResources()
    {
        if (inFlightFence != VK_NULL_HANDLE)
        {
            vkDestroyFence(device, inFlightFence, nullptr);
            inFlightFence = VK_NULL_HANDLE;
        }
        if (renderFinishedSemaphore != VK_NULL_HANDLE)
        {
            vkDestroySemaphore(device, renderFinishedSemaphore, nullptr);
            renderFinishedSemaphore = VK_NULL_HANDLE;
        }
        if (imageAvailableSemaphore != VK_NULL_HANDLE)
        {
            vkDestroySemaphore(device, imageAvailableSemaphore, nullptr);
            imageAvailableSemaphore = VK_NULL_HANDLE;
        }

        if (commandPool != VK_NULL_HANDLE)
        {
            vkDestroyCommandPool(device, commandPool, nullptr);
            commandPool = VK_NULL_HANDLE;
            commandBuffer = VK_NULL_HANDLE;
        }

        if (lineVertexMapped != nullptr)
        {
            vkUnmapMemory(device, lineVertexMemory);
            lineVertexMapped = nullptr;
        }
        if (lineVertexBuffer != VK_NULL_HANDLE)
        {
            vkDestroyBuffer(device, lineVertexBuffer, nullptr);
            lineVertexBuffer = VK_NULL_HANDLE;
        }
        if (lineVertexMemory != VK_NULL_HANDLE)
        {
            vkFreeMemory(device, lineVertexMemory, nullptr);
            lineVertexMemory = VK_NULL_HANDLE;
        }

        if (linePipeline != VK_NULL_HANDLE)
        {
            vkDestroyPipeline(device, linePipeline, nullptr);
            linePipeline = VK_NULL_HANDLE;
        }
        if (linePipelineLayout != VK_NULL_HANDLE)
        {
            vkDestroyPipelineLayout(device, linePipelineLayout, nullptr);
            linePipelineLayout = VK_NULL_HANDLE;
        }

        for (auto fb : lineFramebuffers)
        {
            if (fb != VK_NULL_HANDLE)
                vkDestroyFramebuffer(device, fb, nullptr);
        }
        lineFramebuffers.clear();

        if (lineRenderPass != VK_NULL_HANDLE)
        {
            vkDestroyRenderPass(device, lineRenderPass, nullptr);
            lineRenderPass = VK_NULL_HANDLE;
        }

        if (computePipeline != VK_NULL_HANDLE)
        {
            vkDestroyPipeline(device, computePipeline, nullptr);
            computePipeline = VK_NULL_HANDLE;
        }
        if (computePipelineLayout != VK_NULL_HANDLE)
        {
            vkDestroyPipelineLayout(device, computePipelineLayout, nullptr);
            computePipelineLayout = VK_NULL_HANDLE;
        }

        if (descriptorPool != VK_NULL_HANDLE)
        {
            vkDestroyDescriptorPool(device, descriptorPool, nullptr);
            descriptorPool = VK_NULL_HANDLE;
            descriptorSet = VK_NULL_HANDLE;
        }
        if (descriptorSetLayout != VK_NULL_HANDLE)
        {
            vkDestroyDescriptorSetLayout(device, descriptorSetLayout, nullptr);
            descriptorSetLayout = VK_NULL_HANDLE;
        }

        if (chargeBufferMapped != nullptr)
        {
            vkUnmapMemory(device, chargeBufferMemory);
            chargeBufferMapped = nullptr;
        }
        if (chargeBuffer != VK_NULL_HANDLE)
        {
            vkDestroyBuffer(device, chargeBuffer, nullptr);
            chargeBuffer = VK_NULL_HANDLE;
        }
        if (chargeBufferMemory != VK_NULL_HANDLE)
        {
            vkFreeMemory(device, chargeBufferMemory, nullptr);
            chargeBufferMemory = VK_NULL_HANDLE;
        }

        if (computeImageView != VK_NULL_HANDLE)
        {
            vkDestroyImageView(device, computeImageView, nullptr);
            computeImageView = VK_NULL_HANDLE;
        }
        if (computeImage != VK_NULL_HANDLE)
        {
            vkDestroyImage(device, computeImage, nullptr);
            computeImage = VK_NULL_HANDLE;
        }
        if (computeImageMemory != VK_NULL_HANDLE)
        {
            vkFreeMemory(device, computeImageMemory, nullptr);
            computeImageMemory = VK_NULL_HANDLE;
        }

        for (auto view : swapChainImageViews)
        {
            if (view != VK_NULL_HANDLE)
                vkDestroyImageView(device, view, nullptr);
        }
        swapChainImageViews.clear();
        swapChainImages.clear();

        if (swapChain != VK_NULL_HANDLE)
        {
            vkDestroySwapchainKHR(device, swapChain, nullptr);
            swapChain = VK_NULL_HANDLE;
        }
        swapChainExtent = {};
    }

    void recreateSwapChain()
    {
        if (windowMinimized || width <= 0 || height <= 0)
            return;

        if (vkDeviceWaitIdle(device) != VK_SUCCESS)
            throw std::runtime_error("Impossibile attendere il completamento del device Vulkan!");

        cleanupDeviceResources();
        createSwapChain();
        initComputeResources(queueFamilyIndex);
        framebufferResized = false;
    }

    void cleanupVulkan()
    {
        if (device != VK_NULL_HANDLE)
        {
            vkDeviceWaitIdle(device);
            cleanupDeviceResources();
            vkDestroyDevice(device, nullptr);
            device = VK_NULL_HANDLE;
        }
        if (surface != VK_NULL_HANDLE)
        {
            vkDestroySurfaceKHR(instance, surface, nullptr);
            surface = VK_NULL_HANDLE;
        }
        if (instance != VK_NULL_HANDLE)
        {
            vkDestroyInstance(instance, nullptr);
            instance = VK_NULL_HANDLE;
        }
    }

public:
    std::vector<Charge> charges;

    static LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
    {
        WinINIT *self = reinterpret_cast<WinINIT *>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

        if (uMsg == WM_NCCREATE)
        {
            auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
            self = static_cast<WinINIT *>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
        }

        switch (uMsg)
        {
        case WM_LBUTTONDOWN:
            if (self)
            {
                self->handleMouseDown(hwnd, static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam)), 1.0f);
            }
            return 0;

        case WM_RBUTTONDOWN:
            if (self)
            {
                self->handleMouseDown(hwnd, static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam)), -1.0f);
            }
            return 0;

        case WM_MOUSEWHEEL:
            if (self)
            {
                self->handleMouseWheel(hwnd, wParam, lParam);
            }
            return 0;

        case WM_MOUSEMOVE:
            if (self)
            {
                if (!self->trackingMouseLeave)
                {
                    TRACKMOUSEEVENT trackMouseLeave{};
                    trackMouseLeave.cbSize = sizeof(trackMouseLeave);
                    trackMouseLeave.dwFlags = TME_LEAVE;
                    trackMouseLeave.hwndTrack = hwnd;
                    self->trackingMouseLeave = TrackMouseEvent(&trackMouseLeave) != FALSE;
                }
                self->handleMouseMove(static_cast<float>(GET_X_LPARAM(lParam)), static_cast<float>(GET_Y_LPARAM(lParam)));
            }
            return 0;

        case WM_MOUSELEAVE:
            if (self)
            {
                self->trackingMouseLeave = false;
                self->pointerOverTrash = false;
                if (self->trashButtonPressed)
                    self->trashButtonCancelled = true;
                if (!self->isDragging)
                    self->hoveredChargeIndex = -1;
            }
            return 0;

        case WM_CAPTURECHANGED:
            if (self)
            {
                self->isDragging = false;
                self->draggedChargeIndex = -1;
                self->trashButtonPressed = false;
                self->trashButtonCancelled = false;
            }
            return 0;

        case WM_SIZE:
            if (self)
            {
                self->windowMinimized = (wParam == SIZE_MINIMIZED);
                if (!self->windowMinimized)
                {
                    RECT clientRect{};
                    if (GetClientRect(hwnd, &clientRect))
                    {
                        self->width = clientRect.right - clientRect.left;
                        self->height = clientRect.bottom - clientRect.top;
                    }
                }
                else if (self->trashButtonPressed)
                {
                    self->trashButtonCancelled = true;
                }
                self->framebufferResized = true;
            }
            return 0;

        case WM_ENTERSIZEMOVE:
            if (self)
            {
                self->interactiveResize = true;
                if (self->trashButtonPressed)
                    self->trashButtonCancelled = true;
            }
            return 0;

        case WM_EXITSIZEMOVE:
            if (self)
            {
                self->interactiveResize = false;
                RECT clientRect{};
                if (GetClientRect(hwnd, &clientRect))
                {
                    self->width = clientRect.right - clientRect.left;
                    self->height = clientRect.bottom - clientRect.top;
                }
                self->framebufferResized = true;
            }
            return 0;

        case WM_LBUTTONUP:
        case WM_RBUTTONUP:
            if (self)
            {
                self->handleMouseUp(hwnd, static_cast<float>(GET_X_LPARAM(lParam)),
                                    static_cast<float>(GET_Y_LPARAM(lParam)));
            }
            return 0;

        case WM_DESTROY:
            PostQuitMessage(0);
            return 0;

        case WM_ERASEBKGND:
            return 1;
        }
        return DefWindowProc(hwnd, uMsg, wParam, lParam);
    }

    int Run(HINSTANCE hInstance, int nCmdShow)
    {
        const wchar_t CLASS_NAME[] = L"Vulkan Window Class";

        WNDCLASSW wc = {};
        wc.lpfnWndProc = WindowProc;
        wc.hInstance = hInstance;
        wc.lpszClassName = CLASS_NAME;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);

        RegisterClassW(&wc);

        HWND hwnd = CreateWindowExW(
            0, CLASS_NAME, L"Visualizzatore Linee di Faraday",
            WS_OVERLAPPEDWINDOW,
            CW_USEDEFAULT, CW_USEDEFAULT, width, height,
            nullptr, nullptr, hInstance, this);

        if (hwnd == NULL)
            return 0;

        ShowWindow(hwnd, nCmdShow);

        try
        {
            initVulkan(hwnd, hInstance);
        }
        catch (const std::exception &e)
        {
            MessageBoxA(hwnd, e.what(), "Errore Critico Vulkan", MB_OK | MB_ICONERROR);
            cleanupVulkan();
            return -1;
        }

        MSG msg = {};
        bool isRunning = true;

        try
        {
            while (isRunning)
            {
                while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
                {
                    if (msg.message == WM_QUIT)
                    {
                        isRunning = false;
                        break;
                    }
                    TranslateMessage(&msg);
                    DispatchMessage(&msg);
                }

                if (isRunning && !windowMinimized)
                    updateClearSceneHold(hwnd);

                if (isRunning && !windowMinimized && !interactiveResize &&
                    width > 0 && height > 0)
                {
                    if (framebufferResized)
                        recreateSwapChain();
                    if (!framebufferResized)
                        drawFrame(charges);
                }
            }
        }
        catch (const std::exception &e)
        {
            MessageBoxA(hwnd, e.what(), "Errore runtime Vulkan", MB_OK | MB_ICONERROR);
            cleanupVulkan();
            return -1;
        }

        cleanupVulkan();
        return (int)msg.wParam;
    }
};