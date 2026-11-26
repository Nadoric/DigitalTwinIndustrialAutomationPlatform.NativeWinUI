#pragma once

#include <opencv2/core.hpp>
#include <cstdint>

namespace DigitalTwin
{
    // 数值与历史配方一致，便于直接读取原有产品档案。
    struct Settings
    {
        int filter = 0;
        int kernel_size = 5;
        int edge = 0;
        int derivative_kernel_size = 3;
        int edge_threshold = 50;
        int canny_low = 50;
        int canny_high = 150;
        int close_edge_gaps = 0;
        int edge_closing_size = 3;
        int segmentation = 0;
        int threshold = 160;
        int threshold_upper = 255;
        int invert = 1;
        int morphology = 0;
        double gaussian_sigma = 0;
        double bilateral_sigma_color = 75;
        double bilateral_sigma_space = 75;
        double min_area = 300;
        double match_score = 0.8;
    };

    struct Statistics
    {
        double total_area = 0;
        double area = 0;
        double perimeter = 0;
        double score = 0;
        double mean = 0;
        double deviation = 0;
        std::int64_t pixel_count = 0;
        int count = 0;
        int match_x = 0;
        int match_y = 0;
    };

    enum class Operation
    {
        Original,
        Filter,
        Edges,
        Contours,
        Detect,
        Morphology,
        Match,
        Grayscale,
        Histogram,
        Segment,
        Mask
    };

    struct ImageResult
    {
        cv::Mat image;
        Statistics stats;
    };

    struct Measurement
    {
        cv::Mat annotated;
        cv::Mat binary;
        Statistics stats;

        bool IsSingleTarget() const;
    };

    void Validate(const Settings& settings);
    ImageResult Process(
        const cv::Mat& source,
        Operation operation,
        const Settings& settings,
        const cv::Mat& templateImage = {}
    );
    Measurement Measure(const cv::Mat& source, const Settings& settings);
    double RelativeError(double current, double reference);
}
