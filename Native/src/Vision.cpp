#include "Vision.h"

#include <opencv2/imgproc.hpp>
#include <opencv2/geometry.hpp>
#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <vector>

static_assert(
    CV_VERSION_MAJOR == 5 && CV_VERSION_MINOR == 0 && CV_VERSION_REVISION == 0,
    "The application requires OpenCV 5.0.0"
);

namespace DigitalTwin
{
    namespace
    {
        void require(bool condition, const char* message)
        {
            if (!condition)
            {
                throw std::invalid_argument(message);
            }
        }

        void ValidateImage(const cv::Mat& source)
        {
            require(
                !source.empty() && source.depth() == CV_8U
                    && (source.channels() == 1 || source.channels() == 3 || source.channels() == 4),
                "Expected a nonempty 8-bit Gray/BGR/BGRA image"
            );
        }

        void validate(const Settings& s)
        {
            require(
                s.filter >= 0 && s.filter <= 10 && s.edge >= 0 && s.edge <= 7 && s.segmentation >= 0
                    && s.segmentation <= 2 && s.morphology >= 0 && s.morphology <= 3,
                "Invalid algorithm selection"
            );
            require(
                s.kernel_size >= 3 && s.kernel_size <= 31 && s.kernel_size % 2 == 1
                    && (s.derivative_kernel_size == 3 || s.derivative_kernel_size == 5
                        || s.derivative_kernel_size == 7)
                    && s.edge_closing_size >= 3 && s.edge_closing_size <= 15
                    && s.edge_closing_size % 2 == 1,
                "Invalid kernel size"
            );
            require(
                s.threshold >= 0 && s.threshold <= 255 && s.threshold_upper >= 0
                    && s.threshold_upper <= 255
                    && (s.segmentation != 1 || s.threshold <= s.threshold_upper)
                    && s.edge_threshold >= 0 && s.edge_threshold <= 255 && s.canny_low >= 0
                    && s.canny_high <= 255 && s.canny_low < s.canny_high,
                "Invalid thresholds"
            );
            require(
                std::isfinite(s.gaussian_sigma) && s.gaussian_sigma >= 0 && s.gaussian_sigma <= 100
                    && std::isfinite(s.bilateral_sigma_color) && s.bilateral_sigma_color > 0
                    && s.bilateral_sigma_color <= 1000 && std::isfinite(s.bilateral_sigma_space)
                    && s.bilateral_sigma_space > 0 && s.bilateral_sigma_space <= 1000
                    && std::isfinite(s.min_area) && s.min_area >= 0 && std::isfinite(s.match_score)
                    && s.match_score >= 0 && s.match_score <= 1,
                "Invalid sigma, area or match score"
            );
            require(
                (s.invert == 0 || s.invert == 1)
                    && (s.close_edge_gaps == 0 || s.close_edge_gaps == 1),
                "Boolean fields must be 0 or 1"
            );
        }

        cv::Mat gray_of(const cv::Mat& source)
        {
            if (source.channels() == 1)
            {
                return source.clone();
            }
            cv::Mat gray;
            cv::cvtColor(
                source, gray, source.channels() == 4 ? cv::COLOR_BGRA2GRAY : cv::COLOR_BGR2GRAY
            );
            return gray;
        }

        cv::Mat bgr_of(const cv::Mat& source)
        {
            cv::Mat bgr;
            if (source.channels() == 1)
            {
                cv::cvtColor(source, bgr, cv::COLOR_GRAY2BGR);
            }
            else if (source.channels() == 4)
            {
                cv::cvtColor(source, bgr, cv::COLOR_BGRA2BGR);
            }
            else
            {
                bgr = source.clone();
            }
            return bgr;
        }

        cv::Mat derivative(const cv::Mat& source, int kind, const Settings& s)
        {
            const auto gray = gray_of(source);
            cv::Mat x;
            cv::Mat y;
            cv::Mat magnitude;
            cv::Mat result;
            switch (kind)
            {
                case 2:
                    cv::Sobel(gray, x, CV_32F, 1, 0, s.derivative_kernel_size);
                    cv::Sobel(gray, y, CV_32F, 0, 1, s.derivative_kernel_size);
                    break;

                case 3:
                    cv::Scharr(gray, x, CV_32F, 1, 0);
                    cv::Scharr(gray, y, CV_32F, 0, 1);
                    break;

                case 4:
                {
                    const cv::Mat kx = cv::Mat_<float>({3, 3}, {-1, 0, 1, -1, 0, 1, -1, 0, 1});
                    const cv::Mat ky = cv::Mat_<float>({3, 3}, {-1, -1, -1, 0, 0, 0, 1, 1, 1});
                    cv::filter2D(gray, x, CV_32F, kx);
                    cv::filter2D(gray, y, CV_32F, ky);
                    break;
                }
                case 5:
                {
                    const cv::Mat kx = cv::Mat_<float>({2, 2}, {1, 0, 0, -1});
                    const cv::Mat ky = cv::Mat_<float>({2, 2}, {0, 1, -1, 0});
                    cv::filter2D(gray, x, CV_32F, kx);
                    cv::filter2D(gray, y, CV_32F, ky);
                    break;
                }
                case 6:
                    cv::Laplacian(gray, x, CV_32F, s.derivative_kernel_size);
                    cv::convertScaleAbs(x, result);
                    return result;

                case 7:
                {
                    cv::Mat blurred;
                    cv::GaussianBlur(
                        gray, blurred, cv::Size(s.kernel_size, s.kernel_size), s.gaussian_sigma
                    );
                    cv::Laplacian(blurred, x, CV_32F, s.derivative_kernel_size);
                    cv::convertScaleAbs(x, result);
                    return result;
                }
                default:
                    throw std::invalid_argument("Unknown derivative");
            }
            // 在浮点域保留导数符号，最后再取梯度幅值或绝对值；不按单幅图像的最大值归一化。
            cv::magnitude(x, y, magnitude);
            cv::convertScaleAbs(magnitude, result);
            return result;
        }

        cv::Mat filter(const cv::Mat& source, const Settings& s)
        {
            const auto gray = gray_of(
                source
            ); // 先灰度化再滤波；非线性滤波尤其需要保持这一顺序，才能让建档与识别特征一致。
            if (s.filter == 4)
            {
                return gray;
            }
            if (s.filter >= 5)
            {
                return derivative(gray, s.filter - 5 + 2, s);
            }
            cv::Mat output;
            const cv::Size size(s.kernel_size, s.kernel_size);
            switch (s.filter)
            {
                case 0:
                    cv::GaussianBlur(gray, output, size, s.gaussian_sigma);
                    break;

                case 1:
                    cv::medianBlur(gray, output, s.kernel_size);
                    break;

                case 2:
                    cv::bilateralFilter(
                        gray,
                        output,
                        s.kernel_size,
                        s.bilateral_sigma_color,
                        s.bilateral_sigma_space
                    );
                    break;

                case 3:
                    cv::blur(gray, output, size);
                    break;
            }
            return output;
        }

        cv::Mat segment(const cv::Mat& source, const Settings& s)
        {
            const auto gray = gray_of(source);
            cv::Mat binary;
            if (s.segmentation == 1)
            {
                cv::inRange(gray, cv::Scalar(s.threshold), cv::Scalar(s.threshold_upper), binary);
                if (s.invert)
                {
                    cv::bitwise_not(binary, binary);
                }
            }
            else
            {
                cv::threshold(
                    gray,
                    binary,
                    s.segmentation == 2 ? 0 : s.threshold,
                    255,
                    (s.invert ? cv::THRESH_BINARY_INV : cv::THRESH_BINARY)
                        | (s.segmentation == 2 ? cv::THRESH_OTSU : 0)
                );
            }
            return binary;
        }

        cv::Mat mask(const cv::Mat& filtered, const Settings& s)
        {
            cv::Mat result;
            if (s.edge == 0)
            {
                result = segment(filtered, s);
            }
            else if (s.edge == 1)
            {
                cv::Canny(
                    gray_of(filtered),
                    result,
                    s.canny_low,
                    s.canny_high,
                    s.derivative_kernel_size,
                    true
                );
            }
            else
            {
                cv::threshold(
                    derivative(filtered, s.edge, s),
                    result,
                    s.edge_threshold,
                    255,
                    cv::THRESH_BINARY
                );
            }
            if (s.edge != 0 && s.close_edge_gaps)
            {
                const auto kernel = cv::getStructuringElement(
                    cv::MORPH_RECT, cv::Size(s.edge_closing_size, s.edge_closing_size)
                );
                cv::morphologyEx(result, result, cv::MORPH_CLOSE, kernel);
            }
            return result;
        }

        using Contours = std::vector<std::vector<cv::Point>>;

        Contours contours_of(const cv::Mat& binary, double min_area)
        {
            Contours contours;
            cv::findContours(binary, contours, cv::RETR_EXTERNAL, cv::CHAIN_APPROX_SIMPLE);
            contours.erase(
                std::remove_if(
                    contours.begin(),
                    contours.end(),
                    [=](const auto& c)
                    {
                        return std::abs(cv::contourArea(c)) < min_area;
                    }
                ),
                contours.end()
            );
            return contours;
        }

        cv::Mat histogram(const cv::Mat& source, Statistics& stats)
        {
            const auto gray = gray_of(source);
            cv::Mat hist;
            int channels[] = {0};
            int sizes[] = {256};
            float range[] = {0, 256};
            const float* ranges[] = {range};
            cv::calcHist(&gray, 1, channels, cv::Mat(), hist, 1, sizes, ranges);
            double maximum = 0;
            cv::minMaxLoc(hist, nullptr, &maximum);
            cv::Scalar mean;
            cv::Scalar deviation;
            cv::meanStdDev(gray, mean, deviation);
            stats.mean = mean[0];
            stats.deviation = deviation[0];
            stats.pixel_count = static_cast<int64_t>(gray.total());
            cv::Mat plot(420, 820, CV_8UC3, cv::Scalar::all(255));
            for (int i = 0; i < 256; ++i)
            {
                const int height =
                    maximum <= 0 ? 0 : static_cast<int>(hist.at<float>(i) / maximum * 310);
                cv::rectangle(
                    plot,
                    cv::Point(30 + i * 3, 350 - height),
                    cv::Point(32 + i * 3, 350),
                    cv::Scalar(200, 110, 30),
                    -1
                );
            }
            cv::line(plot, cv::Point(30, 350), cv::Point(800, 350), cv::Scalar::all(0));
            cv::putText(
                plot,
                "0                      Grayscale intensity                      255",
                cv::Point(28, 380),
                cv::FONT_HERSHEY_SIMPLEX,
                .55,
                cv::Scalar::all(0)
            );
            return plot;
        }

        cv::Mat process(
            const cv::Mat& source,
            int op,
            const Settings& s,
            const cv::Mat& templ,
            Statistics& stats
        )
        {
            if (op == 0)
            {
                return source.clone();
            }

            if (op == 1)
            {
                return filter(source, s);
            }

            if (op == 2)
            {
                return mask(filter(source, s), s);
            }

            if (op == 7)
            {
                return gray_of(source);
            }

            if (op == 8)
            {
                return histogram(source, stats);
            }

            if (op == 9)
            {
                return segment(source, s);
            }

            if (op == 10)
            {
                return mask(source, s);
            }

            if (op == 5)
            {
                cv::Mat result;
                const int operations[] = {
                    cv::MORPH_OPEN, cv::MORPH_CLOSE, cv::MORPH_ERODE, cv::MORPH_DILATE
                };
                cv::morphologyEx(
                    segment(source, s),
                    result,
                    operations[s.morphology],
                    cv::getStructuringElement(
                        cv::MORPH_RECT, cv::Size(s.kernel_size, s.kernel_size)
                    )
                );
                return result;
            }

            if (op == 3 || op == 4)
            {
                const auto filtered = filter(source, s);
                const auto contours = contours_of(mask(filtered, s), s.min_area);
                auto output = bgr_of(filtered);
                for (const auto& contour : contours)
                {
                    const double area = std::abs(cv::contourArea(contour));
                    ++stats.count;
                    stats.total_area += area;
                    const auto rect = cv::boundingRect(contour);
                    cv::drawContours(output, Contours{contour}, -1, cv::Scalar(0, 170, 255), 2);
                    if (op == 4)
                    {
                        cv::rectangle(output, rect, cv::Scalar(0, 190, 0), 2);
                        cv::putText(
                            output,
                            cv::format("#%d A:%.0fpx2", stats.count, area),
                            cv::Point(rect.x, std::max(18, rect.y - 8)),
                            cv::FONT_HERSHEY_SIMPLEX,
                            .55,
                            cv::Scalar(0, 120, 0),
                            2
                        );
                    }
                }
                return output;
            }

            if (op == 6)
            {
                ValidateImage(templ);
                const auto& template_image = templ;
                require(
                    template_image.cols <= source.cols && template_image.rows <= source.rows,
                    "Template dimensions exceed source image"
                );
                const auto template_gray = gray_of(template_image);
                cv::Scalar mean;
                cv::Scalar deviation;
                cv::meanStdDev(template_gray, mean, deviation);
                require(deviation[0] >= .001, "Template is constant; select a textured template");
                cv::Mat scores;
                cv::matchTemplate(gray_of(source), template_gray, scores, cv::TM_CCOEFF_NORMED);
                cv::Point location;
                cv::minMaxLoc(scores, nullptr, &stats.score, nullptr, &location);
                const bool matched = stats.score >= s.match_score;
                stats.match_x = location.x;
                stats.match_y = location.y;
                stats.count = matched ? 1 : 0;
                auto output = bgr_of(source);
                const auto color = matched ? cv::Scalar(0, 190, 0) : cv::Scalar(0, 0, 230);
                cv::rectangle(output, cv::Rect(location, template_image.size()), color, 2);
                cv::putText(
                    output,
                    cv::format("%s %.3f", matched ? "MATCH" : "NO MATCH", stats.score),
                    cv::Point(location.x, std::max(20, location.y - 10)),
                    cv::FONT_HERSHEY_SIMPLEX,
                    .65,
                    color,
                    2
                );
                return output;
            }
            throw std::invalid_argument("Unknown image operation");
        }

        double relative_error(double current, double reference)
        {
            require(
                std::isfinite(current) && current >= 0 && std::isfinite(reference) && reference > 0,
                "Invalid feature value or nonpositive reference"
            );
            const double result = std::abs(current - reference) / reference * 100;
            require(std::isfinite(result), "Relative feature error overflow");
            return result;
        }
    }

    void Validate(const Settings& settings)
    {
        validate(settings);
    }

    bool Measurement::IsSingleTarget() const
    {
        return stats.count == 1 && std::isfinite(stats.area) && stats.area > 0
               && std::isfinite(stats.perimeter) && stats.perimeter > 0;
    }

    ImageResult Process(
        const cv::Mat& source,
        Operation operation,
        const Settings& settings,
        const cv::Mat& templateImage
    )
    {
        ValidateImage(source);
        Validate(settings);
        ImageResult result;
        result.image =
            process(source, static_cast<int>(operation), settings, templateImage, result.stats);
        return result;
    }

    Measurement Measure(const cv::Mat& source, const Settings& settings)
    {
        ValidateImage(source);
        Validate(settings);
        Measurement result;
        const auto filtered = filter(source, settings);
        result.binary = mask(filtered, settings);
        const auto contours = contours_of(result.binary, settings.min_area);
        result.annotated = bgr_of(filtered);
        result.stats.count = static_cast<int>(contours.size());
        if (!contours.empty())
        {
            cv::drawContours(result.annotated, contours, -1, cv::Scalar(0, 180, 0), 2);
        }
        if (contours.size() == 1)
        {
            result.stats.area = std::abs(cv::contourArea(contours.front()));
            result.stats.perimeter = cv::arcLength(contours.front(), true);
            cv::putText(
                result.annotated,
                cv::format("A=%.1fpx2  P=%.1fpx", result.stats.area, result.stats.perimeter),
                cv::Point(12, 28),
                cv::FONT_HERSHEY_SIMPLEX,
                .65,
                cv::Scalar(0, 130, 0),
                2
            );
        }
        return result;
    }

    double RelativeError(double current, double reference)
    {
        return relative_error(current, reference);
    }
}
